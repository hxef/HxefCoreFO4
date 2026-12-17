#include "hxef/Placed.h"

#include "hxef/Events.h"
#include "hxef/Forms.h"
#include "hxef/Log.h"
#include "hxef/Patch/Site.h"

#include <algorithm>
#include <atomic>
#include <bit>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <exception>
#include <mutex>
#include <string>
#include <system_error>
#include <thread>
#include <unordered_set>

namespace hxef::Placed
{
	namespace
	{
		// -------------------------------------------------------------------
		// Vanilla's plugin file reader
		// -------------------------------------------------------------------

		// The fork's TESFile and TESForm::AddCompileIndex name AE IDs only
		// (include/RE/IDs.h, TESFile and TESForm), and GetThreadSafeFile and
		// Rewind not at all, so the walk keeps both sides here. Each is a row
		// for the fork's next batch: the OG ID beside the AE one, and the 2
		// new names. The OG IDs are the Address Library's for the addresses
		// read on OG. Rewind and Seek (AE 2192532, OG 71020) are read on both
		// exes, with the same body line for line, Rewind with its 1 bool.
		// Seek, OpenTES, CloseTES and NextGroup are not called: the walk
		// reads every record in order, on a copy vanilla opens itself.
		constexpr RE::RuntimeID GET_THREAD_SAFE_FILE{ 2192556, 1287817 };
		constexpr RE::RuntimeID REWIND{ 2192525, 1096742 };
		constexpr RE::RuntimeID NEXT_FORM{ 2192527, 644374 };
		constexpr RE::RuntimeID GET_TES_CHUNK{ 2192536, 641361 };
		constexpr RE::RuntimeID NEXT_CHUNK{ 2192537, 1252764 };
		constexpr RE::RuntimeID GET_CHUNK_DATA{ 2192538, 188910 };
		constexpr RE::RuntimeID ADD_COMPILE_INDEX{ 2193152, 1315637 };

		// What each does, as the lead's reads give it. GetThreadSafeFile hands
		// the main thread the file itself, opened first when it was closed,
		// and any other thread a copy of its own, opened by vanilla, with a
		// buffer of a_size. Rewind puts the file back at its first record and
		// reads that record's header when a_readHeader is set. NextForm steps
		// to the next record, into groups, past records flagged ignored when
		// a_skipIgnored is set, false at the file's end. GetTESChunk gives the
		// type of the chunk the file stands on, reading the first chunk's
		// header after NextForm, 0 for none. NextChunk steps to the next
		// chunk, false past the record's last. GetChunkData copies the chunk's
		// bytes, a compressed record inflated. AddCompileIndex turns a form ID
		// written in the file into its load order ID.
		using GetThreadSafeFile_t = RE::TESFile*(RE::TESFile* a_file, std::uint32_t a_size);
		using Rewind_t = void(RE::TESFile* a_file, bool a_readHeader);
		using NextForm_t = bool(RE::TESFile* a_file, bool a_skipIgnored);
		using GetTESChunk_t = std::uint32_t(RE::TESFile* a_file);
		using NextChunk_t = bool(RE::TESFile* a_file);
		using GetChunkData_t = bool(RE::TESFile* a_file, void* a_data, std::uint32_t a_size);
		using AddCompileIndex_t = void(std::uint32_t* a_id, RE::TESFile* a_file);

		struct Calls
		{
			GetThreadSafeFile_t* threadSafeFile = nullptr;
			Rewind_t*            rewind = nullptr;
			NextForm_t*          nextForm = nullptr;
			GetTESChunk_t*       chunk = nullptr;
			NextChunk_t*         nextChunk = nullptr;
			GetChunkData_t*      chunkData = nullptr;
			AddCompileIndex_t*   addCompileIndex = nullptr;
		};

		// Set by Start on the main thread before the walk's thread is made,
		// and only read after.
		Calls g_calls;

		// The buffer vanilla's cell loader asks for when it takes a copy.
		constexpr std::uint32_t COPY_BUFFER = 0x4000;

		// The record types the walk reads itself.
		constexpr auto CELL = Type("CELL");
		constexpr auto WRLD = Type("WRLD");
		constexpr auto REFR = Type("REFR");
		constexpr auto ACHR = Type("ACHR");

		// The chunks it reads of them, by xEdit's names.
		constexpr auto DATA = Type("DATA");  // CELL: flags. REFR and ACHR: position and rotation
		constexpr auto NAME = Type("NAME");  // the base
		constexpr auto XTEL = Type("XTEL");  // a door's target
		constexpr auto XESP = Type("XESP");  // the enable parent
		constexpr auto XLCM = Type("XLCM");  // the level modifier
		constexpr auto XEZN = Type("XEZN");  // the encounter zone, of a ref or a cell
		constexpr auto XLRT = Type("XLRT");  // the location ref types
		constexpr auto XLKR = Type("XLKR");  // the linked refs
		constexpr auto XCLC = Type("XCLC");  // a cell's grid
		constexpr auto XCLW = Type("XCLW");  // a cell's own water height
		constexpr auto XLCN = Type("XLCN");  // a cell's location
		constexpr auto DNAM = Type("DNAM");  // WRLD: default land and water height
		constexpr auto WNAM = Type("WNAM");  // WRLD: the parent worldspace
		constexpr auto PNAM = Type("PNAM");  // WRLD: what it takes from its parent

		// CELL's DATA flags.
		constexpr std::uint8_t INTERIOR = 0x01;
		constexpr std::uint8_t HAS_WATER = 0x02;

		// What XCLW holds for a cell with no water height of its own, read as
		// bits: 0x7F7FFFFF, the largest float. Every "Default" water height
		// of vanilla's files holds it.
		constexpr std::uint32_t NO_OWN_WATER = 0x7F7FFFFF;

		// XESP's flag of a ref enabled while its parent is disabled.
		constexpr std::uint8_t OPPOSITE = 0x01;

		// The chunks read whole, as the file lays them out, little end first.
		// A form ID in them is raw and goes through Record::Mapped.
		struct Placing  // DATA of a REFR or ACHR
		{
			float at[3];
			float angle[3];
		};
		struct EnableParent  // XESP
		{
			std::uint32_t parent;
			std::uint8_t  flags;
			std::uint8_t  pad[3];
		};
		struct LinkedRef  // XLKR, 1 or more in a chunk
		{
			std::uint32_t keyword;
			std::uint32_t ref;
		};
		struct Grid  // XCLC
		{
			std::int32_t  x;
			std::int32_t  y;
			std::uint32_t flags;
		};
		struct WorldHeights  // DNAM of a WRLD
		{
			float land;
			float water;
		};
		static_assert(sizeof(Placing) == 24 && sizeof(EnableParent) == 8 && sizeof(LinkedRef) == 8 && sizeof(Grid) == 12);
		static_assert(sizeof(WorldHeights) == 8);

		// The first a_least bytes of a_chunk and as many more as fit into
		// a_out, false with a_out untouched when it is shorter or missing.
		template <class T>
		bool ReadChunk(const Chunk* a_chunk, T& a_out, std::size_t a_least = sizeof(T))
		{
			if (!a_chunk || a_chunk->data.size() < a_least) {
				return false;
			}
			std::memcpy(&a_out, a_chunk->data.data(), std::min(a_chunk->data.size(), sizeof(T)));
			return true;
		}

		template <class F>
		F* Call(const RE::RuntimeID& a_id)
		{
			return reinterpret_cast<F*>(a_id.address());
		}

		// Whether this game has every reader function, so no call can stop
		// the game.
		bool FindCalls()
		{
			const Patch::Needed ids[]{
				{ GET_THREAD_SAFE_FILE, "TESFile::GetThreadSafeFile" },
				{ REWIND, "TESFile::Rewind" },
				{ NEXT_FORM, "TESFile::NextForm" },
				{ GET_TES_CHUNK, "TESFile::GetTESChunk" },
				{ NEXT_CHUNK, "TESFile::NextChunk" },
				{ GET_CHUNK_DATA, "TESFile::GetChunkData" },
				{ ADD_COMPILE_INDEX, "TESForm::AddCompileIndex" },
			};
			if (!Patch::Has(ids, "the plugin files are not read", REX::ELogLevel::Warning)) {
				return false;
			}
			g_calls.threadSafeFile = Call<GetThreadSafeFile_t>(GET_THREAD_SAFE_FILE);
			g_calls.rewind = Call<Rewind_t>(REWIND);
			g_calls.nextForm = Call<NextForm_t>(NEXT_FORM);
			g_calls.chunk = Call<GetTESChunk_t>(GET_TES_CHUNK);
			g_calls.nextChunk = Call<NextChunk_t>(NEXT_CHUNK);
			g_calls.chunkData = Call<GetChunkData_t>(GET_CHUNK_DATA);
			g_calls.addCompileIndex = Call<AddCompileIndex_t>(ADD_COMPILE_INDEX);
			return true;
		}

		// -------------------------------------------------------------------
		// The walk's state
		// -------------------------------------------------------------------

		struct File
		{
			RE::TESFile* file = nullptr;
			std::string  name;
		};

		struct Job
		{
			std::vector<File> files;
			Walk              walk;
			std::uint64_t     generation = 0;
		};

		struct State
		{
			std::mutex              lock;
			std::condition_variable ended;
			bool                    running = false;
			std::atomic<bool>       stop{ false };
			// Moves on at each Stop, so a result of an earlier walk is
			// thrown away.
			std::atomic<std::uint64_t> generation{ 0 };
		};

		// Made once and never freed, so the walk's thread never meets it
		// gone as the game quits.
		State& TheState()
		{
			static auto* state = new State;
			return *state;
		}
	}

	// -----------------------------------------------------------------------
	// Record and Table
	// -----------------------------------------------------------------------

	const Chunk* Record::First(std::uint32_t a_type) const noexcept
	{
		const auto found = std::ranges::find(_chunks, a_type, &Chunk::type);
		return found != _chunks.end() ? &*found : nullptr;
	}

	RE::TESFormID Record::Mapped(std::uint32_t a_raw) const
	{
		if (a_raw == 0 || !_copy) {
			return 0;
		}
		auto id = a_raw;
		g_calls.addCompileIndex(&id, _copy);
		return id;
	}

	RE::TESFormID Record::MappedAt(const Chunk& a_chunk, std::size_t a_offset) const
	{
		if (a_chunk.data.size() < a_offset + sizeof(std::uint32_t)) {
			return 0;
		}
		std::uint32_t raw = 0;
		std::memcpy(&raw, a_chunk.data.data() + a_offset, sizeof(raw));
		return Mapped(raw);
	}

	const Cell* Table::CellOf(RE::TESFormID a_cell) const
	{
		const auto found = std::ranges::lower_bound(cells, a_cell, {}, &Cell::id);
		return found != cells.end() && found->id == a_cell ? std::to_address(found) : nullptr;
	}

	const World* Table::WorldOf(RE::TESFormID a_world) const
	{
		const auto found = worlds.find(a_world);
		return found != worlds.end() ? &found->second : nullptr;
	}

	std::span<const Link> Table::LinksOf(const Ref& a_ref) const
	{
		if (a_ref.linksFrom > links.size() || a_ref.linksCount > links.size() - a_ref.linksFrom) {
			return {};
		}
		return std::span{ links }.subspan(a_ref.linksFrom, a_ref.linksCount);
	}

	// -----------------------------------------------------------------------
	// The walk, on its own thread
	// -----------------------------------------------------------------------

	struct Walker
	{
		// A door's cell and the door it leads to, as the files give them.
		struct Teleport
		{
			RE::TESFormID cell = 0;
			RE::TESFormID target = 0;
		};

		explicit Walker(Job& a_job) :
			job(a_job)
		{
			for (auto& reader : job.walk.readers) {
				for (const auto type : reader.types) {
					readers[type].push_back(&reader);
				}
			}
		}

		Job&                                                       job;
		std::unordered_map<std::uint32_t, std::vector<Reader*>>   readers;
		std::unordered_map<RE::TESFormID, Ref>                     refs;
		std::unordered_map<RE::TESFormID, std::vector<Link>>       links;  // of the kept refs with any
		std::unordered_map<RE::TESFormID, Teleport>                doors;
		std::unordered_map<RE::TESFormID, bool>                    keepBase;
		std::unordered_map<RE::TESFormID, Cell>                    cells;
		std::unordered_map<RE::TESFormID, World>                   worlds;
		std::string                                                data;
		std::vector<std::pair<std::uint32_t, std::size_t>>         spans;
		Record                                                     record;
		std::size_t                                                records = 0;
		std::size_t                                                unread = 0;

		// Whether the table keeps refs of a_base, asked once per base.
		bool Keeps(RE::TESFormID a_base)
		{
			if (!job.walk.keepBase || a_base == 0) {
				return false;
			}
			if (const auto found = keepBase.find(a_base); found != keepBase.end()) {
				return found->second;
			}
			// The form map is read under its own lock.
			const auto* form = RE::TESForm::GetFormByID(a_base);
			const auto  keep = form && job.walk.keepBase(form->GetFormType());
			keepBase.emplace(a_base, keep);
			return keep;
		}

		// Reads every chunk of the record the copy stands on into the
		// record, in the file's order.
		void ReadChunks(RE::TESFile& a_copy)
		{
			data.clear();
			spans.clear();
			std::vector<std::uint32_t> types;
			for (auto type = g_calls.chunk(&a_copy); type != 0; type = g_calls.nextChunk(&a_copy) ? g_calls.chunk(&a_copy) : 0) {
				const auto size = a_copy.actualChunkSize;
				const auto at = data.size();
				data.resize(at + size);
				if (size > 0 && !g_calls.chunkData(&a_copy, data.data() + at, size)) {
					data.resize(at);
					continue;
				}
				types.push_back(type);
				spans.emplace_back(at, size);
			}
			record._chunks.clear();
			for (std::size_t i = 0; i < types.size(); i++) {
				record._chunks.push_back({ types[i], std::string_view{ data }.substr(spans[i].first, spans[i].second) });
			}
		}

		// A kept ref's own fields, read from the record it stands on, and its
		// links into links.
		Ref ReadRef(RE::TESFormID a_base, RE::TESFormID a_cell)
		{
			Ref ref;
			ref.ref = record.Id();
			ref.base = a_base;
			ref.cell = a_cell;
			ref.flags = record.Flags();
			if (Placing placing{}; ReadChunk(record.First(DATA), placing)) {
				ref.at = { placing.at[0], placing.at[1], placing.at[2] };
				ref.angle = { placing.angle[0], placing.angle[1], placing.angle[2] };
				ref.cellX = CellAt(ref.at.x);
				ref.cellY = CellAt(ref.at.y);
			}
			// The parent from 4 bytes on, the flag byte only when it is there.
			if (EnableParent parent{}; ReadChunk(record.First(XESP), parent, sizeof(parent.parent))) {
				ref.enableParent = record.Mapped(parent.parent);
				ref.parentOpposite = (parent.flags & OPPOSITE) != 0;
			}
			if (std::int32_t level = 0; ReadChunk(record.First(XLCM), level)) {
				ref.levelMod = level;
			}
			if (const auto* zone = record.First(XEZN)) {
				ref.zone = record.MappedAt(*zone);
			}
			if (const auto* types = record.First(XLRT)) {
				ref.refType = record.MappedAt(*types);
			}
			std::vector<Link> own;
			for (const auto& chunk : record.Chunks()) {
				if (chunk.type != XLKR) {
					continue;
				}
				for (std::size_t at = 0; at + sizeof(LinkedRef) <= chunk.data.size(); at += sizeof(LinkedRef)) {
					own.push_back({ record.MappedAt(chunk, at), record.MappedAt(chunk, at + sizeof(LinkedRef::keyword)) });
				}
			}
			if (own.empty()) {
				links.erase(ref.ref);
			} else {
				links.insert_or_assign(ref.ref, std::move(own));
			}
			return ref;
		}

		// A REFR or ACHR: kept by its base, its door kept by its target, a
		// deleted one removed.
		void ReadPlaced(std::uint32_t a_type, RE::TESFormID a_cell)
		{
			const auto id = record.Id();
			if (record.Deleted()) {
				refs.erase(id);
				links.erase(id);
				doors.erase(id);
				return;
			}
			const auto* name = record.First(NAME);
			const auto  base = name ? record.MappedAt(*name) : 0;
			if (Keeps(base)) {
				refs.insert_or_assign(id, ReadRef(base, a_cell));
			} else {
				refs.erase(id);
				links.erase(id);
			}
			if (const auto* teleport = record.First(XTEL); teleport && a_type == REFR) {
				doors.insert_or_assign(id, Teleport{ a_cell, record.MappedAt(*teleport) });
			} else {
				doors.erase(id);
			}
		}

		// A CELL, a_world the worldspace whose group it sits in.
		void ReadCell(RE::TESFormID a_world)
		{
			const auto id = record.Id();
			if (record.Deleted()) {
				cells.erase(id);
				return;
			}
			std::uint8_t flags = 0;
			(void)ReadChunk(record.First(DATA), flags);
			Cell cell;
			cell.id = id;
			cell.interior = (flags & INTERIOR) != 0;
			cell.world = cell.interior ? 0 : a_world;
			cell.persistent = (record.Flags() & PERSISTENT) != 0;
			cell.hasWater = (flags & HAS_WATER) != 0;
			// The persistent cell holds refs from every place, so it has no
			// grid of its own.
			if (Grid grid{}; !cell.interior && !cell.persistent && ReadChunk(record.First(XCLC), grid, sizeof(grid.x) + sizeof(grid.y))) {
				cell.grid = true;
				cell.x = grid.x;
				cell.y = grid.y;
			}
			// The marker and a missing chunk both leave water NaN, none of its
			// own.
			if (std::uint32_t bits = 0; ReadChunk(record.First(XCLW), bits) && bits != NO_OWN_WATER) {
				cell.water = std::bit_cast<float>(bits);
			}
			if (const auto* location = record.First(XLCN)) {
				cell.location = record.MappedAt(*location);
			}
			if (const auto* zone = record.First(XEZN)) {
				cell.zone = record.MappedAt(*zone);
			}
			cells.insert_or_assign(id, cell);
		}

		// A WRLD.
		void ReadWorld()
		{
			const auto id = record.Id();
			if (record.Deleted()) {
				worlds.erase(id);
				return;
			}
			World world;
			if (WorldHeights heights{}; ReadChunk(record.First(DNAM), heights)) {
				world.water = heights.water;
			}
			if (const auto* parent = record.First(WNAM)) {
				world.parent = record.MappedAt(*parent);
			}
			(void)ReadChunk(record.First(PNAM), world.parentFlags, 1);
			worlds.insert_or_assign(id, world);
		}

		void ReadFile(const File& a_file)
		{
			auto* copy = g_calls.threadSafeFile(a_file.file, COPY_BUFFER);
			if (!copy || copy == a_file.file) {
				unread++;
				REX::WARN("The plugin file {:s} gave no copy of its own to read, so its placed refs are left out.", a_file.name);
				return;
			}
			auto&         state = TheState();
			RE::TESFormID world = 0;
			RE::TESFormID cell = 0;
			record._file = a_file.name;
			record._copy = copy;
			g_calls.rewind(copy, true);
			do {
				const auto& header = copy->currentform;
				const auto  type = header.form;
				const auto  own = type == CELL || type == WRLD || type == REFR || type == ACHR;
				const auto  theirs = readers.find(type);
				if (type == Type("GRUP") || type == Type("TES4")) {
					continue;
				}
				records++;
				if (!own && theirs == readers.end()) {
					continue;
				}
				record._type = type;
				record._id = header.formID;
				record._flags = header.flags;
				ReadChunks(*copy);
				if (type == WRLD) {
					world = record.Id();
					ReadWorld();
				} else if (type == CELL) {
					cell = record.Id();
					ReadCell(world);
				} else if (type == REFR || type == ACHR) {
					ReadPlaced(type, cell);
				}
				if (theirs != readers.end()) {
					for (auto* reader : theirs->second) {
						reader->read(record);
					}
				}
			} while (!state.stop.load() && g_calls.nextForm(copy, true));
			record._copy = nullptr;
		}

		std::shared_ptr<Table> Run()
		{
			const auto start = std::chrono::steady_clock::now();
			auto&      state = TheState();
			auto       table = std::make_shared<Table>();
			for (const auto& file : job.files) {
				if (state.stop.load()) {
					return nullptr;
				}
				table->files++;
				ReadFile(file);
			}
			if (state.stop.load()) {
				return nullptr;
			}

			// Each vector is reserved to its exact size, so the table holds
			// no spare room.
			table->refs.reserve(refs.size());
			for (const auto& [id, ref] : refs) {
				table->refs.push_back(ref);
			}
			std::size_t linked = 0;
			for (const auto& [id, own] : links) {
				linked += own.size();
			}
			table->links.reserve(linked);
			std::ranges::sort(table->refs, {}, &Ref::ref);
			for (auto& ref : table->refs) {
				const auto own = links.find(ref.ref);
				if (own == links.end()) {
					continue;
				}
				ref.linksFrom = static_cast<std::uint32_t>(table->links.size());
				ref.linksCount = static_cast<std::uint32_t>(own->second.size());
				table->links.insert(table->links.end(), own->second.begin(), own->second.end());
			}
			std::size_t lost = 0;
			table->doors.reserve(doors.size());
			for (const auto& [id, door] : doors) {
				const auto target = doors.find(door.target);
				lost += target == doors.end() ? 1 : 0;
				table->doors.push_back({ id, door.cell, door.target, target != doors.end() ? target->second.cell : 0 });
			}
			std::ranges::sort(table->doors, {}, &Door::ref);
			table->cells.reserve(cells.size());
			for (const auto& [id, cell] : cells) {
				table->cells.push_back(cell);
			}
			std::ranges::sort(table->cells, {}, &Cell::id);
			cells.clear();
			table->worlds = std::move(worlds);
			table->records = records;
			table->unread = unread;
			table->ms = Log::MsSince(start);

			std::unordered_set<RE::TESFormID> holding;
			for (const auto& ref : table->refs) {
				holding.insert(ref.cell);
			}
			REX::INFO("Placed refs read in {:.0f} ms from {:d} files: {:d} records, {:d} refs kept in {:d} cells, {:d} doors with a target, {:d} of "
					  "the targets in no file.",
				table->ms, table->files, table->records, table->refs.size(), holding.size(), table->doors.size(), lost);
			return table;
		}
	};

	namespace
	{
		void Walked(std::shared_ptr<Job> a_job)
		{
			auto& state = TheState();
			try {
				Walker walker{ *a_job };
				auto   table = walker.Run();
				if (table && state.generation.load() == a_job->generation) {
					auto done = std::move(a_job->walk.done);
					const auto generation = a_job->generation;
					const auto queued = Events::Later([done = std::move(done), table = std::move(table), generation] {
						if (TheState().generation.load() == generation && done) {
							done(table);
						}
					});
					if (!queued) {
						REX::WARN("F4SE has no task queue, so what the plugin files hold is not used.");
					}
				}
			} catch (const std::exception& a_error) {
				REX::ERROR("The plugin files could not be read to their end: {:s}.", a_error.what());
			}
			// The job and its readers go before the walk is marked over, so
			// Stop never returns while a reader still holds the plugin's
			// table.
			a_job.reset();
			{
				const std::scoped_lock l{ state.lock };
				state.running = false;
			}
			state.ended.notify_all();
		}
	}

	// -----------------------------------------------------------------------
	// Start and Stop
	// -----------------------------------------------------------------------

	bool Start(Walk a_walk)
	{
		auto& state = TheState();
		{
			const std::scoped_lock l{ state.lock };
			if (state.running) {
				REX::WARN("The plugin files are already being read, so a second walk does not start.");
				return false;
			}
		}
		if (!g_dataHandler || !FindCalls()) {
			return false;
		}

		auto job = std::make_shared<Job>();
		job->walk = std::move(a_walk);
		job->generation = state.generation.load();
		std::size_t opened = 0;
		for (auto* file : g_dataHandler->files) {
			if (!file || !file->IsActive()) {
				continue;
			}
			// On the main thread vanilla gives the file itself and opens it
			// when it is closed, so the walk's thread never opens the game's
			// own file object. Its copy is then made from an open file.
			const auto wasOpen = file->file != nullptr;
			(void)g_calls.threadSafeFile(file, COPY_BUFFER);
			opened += !wasOpen && file->file ? 1 : 0;
			job->files.push_back({ file, std::string{ file->GetFilename() } });
		}
		REX::DEBUG("Placed: {:d} active files, {:d} of them opened on the main thread for the walk.", job->files.size(), opened);

		{
			const std::scoped_lock l{ state.lock };
			state.running = true;
		}
		state.stop.store(false);
		try {
			std::thread{ Walked, std::move(job) }.detach();
		} catch (const std::system_error& a_error) {
			{
				const std::scoped_lock l{ state.lock };
				state.running = false;
			}
			REX::WARN("No thread to read the plugin files on ({:s}), so what they hold is not used.", a_error.what());
			return false;
		}
		return true;
	}

	void Stop()
	{
		auto& state = TheState();
		state.generation.fetch_add(1);
		state.stop.store(true);
		std::unique_lock l{ state.lock };
		state.ended.wait(l, [&state] { return !state.running; });
	}

	bool Running()
	{
		auto&                  state = TheState();
		const std::scoped_lock l{ state.lock };
		return state.running;
	}
}
