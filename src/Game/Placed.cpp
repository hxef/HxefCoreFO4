#include "hxef/Placed.h"

#include "hxef/Events.h"
#include "hxef/Forms.h"
#include "hxef/Log.h"

#include <algorithm>
#include <atomic>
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
		// the lead read on OG, but Rewind's, whose OG address comes from a
		// static read: from a static read, awaits the lead's glance.
		// Seek (AE 2192532, OG 71020, from a static read, awaits the lead's
		// glance), OpenTES, CloseTES and NextGroup are not called: the walk
		// reads every record in order, on a copy vanilla opens itself.
		constexpr RE::RuntimeID GET_THREAD_SAFE_FILE{ 2192556, 1287817 };
		constexpr RE::RuntimeID REWIND{ 2192525, 1096742 };  // OG from a static read, awaits the lead's glance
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
		constexpr auto DATA = Type("DATA");
		constexpr auto NAME = Type("NAME");
		constexpr auto XTEL = Type("XTEL");

		// CELL's DATA flag of an interior.
		constexpr std::uint8_t INTERIOR = 0x01;

		template <class F>
		F* Call(const RE::RuntimeID& a_id)
		{
			return reinterpret_cast<F*>(a_id.address());
		}

		// Whether this game has every reader function, so no call can stop
		// the game.
		bool FindCalls()
		{
			const std::pair<const RE::RuntimeID*, const char*> ids[]{
				{ &GET_THREAD_SAFE_FILE, "TESFile::GetThreadSafeFile" },
				{ &REWIND, "TESFile::Rewind" },
				{ &NEXT_FORM, "TESFile::NextForm" },
				{ &GET_TES_CHUNK, "TESFile::GetTESChunk" },
				{ &NEXT_CHUNK, "TESFile::NextChunk" },
				{ &GET_CHUNK_DATA, "TESFile::GetChunkData" },
				{ &ADD_COMPILE_INDEX, "TESForm::AddCompileIndex" },
			};
			for (const auto& [id, name] : ids) {
				if (!id->has()) {
					REX::WARN("The plugin files are not read: this game version's Address Library has no {:s}.", name);
					return false;
				}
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
		const auto found = cells.find(a_cell);
		return found != cells.end() ? &found->second : nullptr;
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
		std::unordered_map<RE::TESFormID, Teleport>                doors;
		std::unordered_map<RE::TESFormID, bool>                    keepBase;
		std::unordered_map<RE::TESFormID, Cell>                    cells;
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

		// A REFR or ACHR: kept by its base, its door kept by its target, a
		// deleted one removed.
		void ReadPlaced(std::uint32_t a_type, RE::TESFormID a_cell)
		{
			const auto id = record.Id();
			if (record.Deleted()) {
				refs.erase(id);
				doors.erase(id);
				return;
			}
			const auto* name = record.First(NAME);
			const auto  base = name ? record.MappedAt(*name) : 0;
			if (Keeps(base)) {
				refs.insert_or_assign(id, Ref{ id, base, a_cell, record.Flags() });
			} else {
				refs.erase(id);
			}
			if (const auto* teleport = record.First(XTEL); teleport && a_type == REFR) {
				doors.insert_or_assign(id, Teleport{ a_cell, record.MappedAt(*teleport) });
			} else {
				doors.erase(id);
			}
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
				} else if (type == CELL) {
					cell = record.Id();
					if (record.Deleted()) {
						cells.erase(cell);
					} else {
						const auto* flags = record.First(DATA);
						const auto  interior = flags && !flags->data.empty() && (static_cast<std::uint8_t>(flags->data[0]) & INTERIOR) != 0;
						cells.insert_or_assign(cell, Cell{ interior ? 0 : world, interior, (record.Flags() & PERSISTENT) != 0 });
					}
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

			table->refs.reserve(refs.size());
			for (const auto& [id, ref] : refs) {
				table->refs.push_back(ref);
			}
			std::ranges::sort(table->refs, {}, &Ref::ref);
			std::size_t lost = 0;
			for (const auto& [id, door] : doors) {
				const auto target = doors.find(door.target);
				lost += target == doors.end() ? 1 : 0;
				table->doors.push_back({ id, door.cell, door.target, target != doors.end() ? target->second.cell : 0 });
			}
			std::ranges::sort(table->doors, {}, &Door::ref);
			table->cells = std::move(cells);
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
