#pragma once

#include <RE/Fallout.h>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

// The plugin files read once at a data load, every active file in load order,
// through vanilla's own plugin file reader. It gives what memory does not
// hold as the game starts: the placed refs of every cell, also of the cells
// that have never loaded, each in its cell, and the doors that lead from 1
// cell into another. Readers of a plugin's own ride the same walk and read
// any record type they ask for, such as a quest's aliases or a record's
// scripts.
//
// The walk runs on a thread of its own while the main menu shows. It never
// moves the game's own file objects: on the main thread Start asks vanilla
// for each file once, which opens a closed file as vanilla does, and the
// walk's thread then asks vanilla for a copy of each file that only that
// thread reads (TESFile::GetThreadSafeFile, the call vanilla's cell loader
// makes on its own threads).
//
// Which record wins: the files are read in load order, a later file's record
// of a form ID replaces the earlier one, and a record with the deleted flag
// removes it, as vanilla loads them. The table holds load order IDs, so it
// belongs to 1 data load: Stop at the feature's Unload drops a walk that
// still runs, and a result that comes after it is thrown away.
namespace hxef::Placed
{
	// A record or chunk type by its 4 letters as the file writes them, so
	// Type("REFR") equals the type the reader gives for a REFR record.
	[[nodiscard]] consteval std::uint32_t Type(const char (&a_letters)[5]) noexcept
	{
		return static_cast<std::uint32_t>(static_cast<std::uint8_t>(a_letters[0])) |
		       static_cast<std::uint32_t>(static_cast<std::uint8_t>(a_letters[1])) << 8 |
		       static_cast<std::uint32_t>(static_cast<std::uint8_t>(a_letters[2])) << 16 |
		       static_cast<std::uint32_t>(static_cast<std::uint8_t>(a_letters[3])) << 24;
	}

	// The record flags the walk and its readers test.
	inline constexpr std::uint32_t DELETED = 0x20;       // the record removes the form
	inline constexpr std::uint32_t PERSISTENT = 0x400;   // a persistent ref, or a worldspace's persistent cell
	inline constexpr std::uint32_t PARTIAL = 0x4000;     // Partial Form: the record adds to the copy before it, as a quest of a DLC does

	// 1 chunk of a record: its type and its bytes, as vanilla's reader gives
	// them, a compressed record already inflated.
	struct Chunk
	{
		std::uint32_t    type = 0;
		std::string_view data;
	};

	// The record the walk stands on, handed to a Reader on the walk's thread.
	// Its chunks are read once and live until the reader returns.
	class Record
	{
	public:
		[[nodiscard]] std::uint32_t Type() const noexcept { return _type; }

		// The record's own form ID as the load order has it.
		[[nodiscard]] RE::TESFormID Id() const noexcept { return _id; }

		[[nodiscard]] std::uint32_t Flags() const noexcept { return _flags; }
		[[nodiscard]] bool          Deleted() const noexcept { return (_flags & DELETED) != 0; }
		[[nodiscard]] bool          Partial() const noexcept { return (_flags & PARTIAL) != 0; }

		// The plugin file the record comes from, "Fallout4.esm".
		[[nodiscard]] std::string_view File() const noexcept { return _file; }

		// Every chunk in the file's order.
		[[nodiscard]] std::span<const Chunk> Chunks() const noexcept { return _chunks; }

		// The first chunk of a_type, or nothing.
		[[nodiscard]] const Chunk* First(std::uint32_t a_type) const noexcept;

		// A form ID written inside a chunk as the load order has it, mapped
		// by vanilla's own TESForm::AddCompileIndex for this file. 0, no
		// form, stays 0.
		[[nodiscard]] RE::TESFormID Mapped(std::uint32_t a_raw) const;

		// The form ID in the first 4 bytes of a_chunk from a_offset on,
		// mapped, 0 when the chunk is shorter.
		[[nodiscard]] RE::TESFormID MappedAt(const Chunk& a_chunk, std::size_t a_offset = 0) const;

	private:
		friend struct Walker;

		std::uint32_t       _type = 0;
		RE::TESFormID       _id = 0;
		std::uint32_t       _flags = 0;
		std::string_view    _file;
		std::vector<Chunk>  _chunks;
		RE::TESFile*        _copy = nullptr;
	};

	// A reader of the plugin's own: the record types it reads and what it
	// does with each, on the walk's thread, in load order, the deleted ones
	// too. It keeps what it reads in its own table, which the plugin reads
	// in Walk::done, after the walk.
	struct Reader
	{
		std::vector<std::uint32_t>    types;
		std::function<void(Record&)> read;
	};

	// 1 placed ref the walk kept.
	struct Ref
	{
		RE::TESFormID ref = 0;
		RE::TESFormID base = 0;
		RE::TESFormID cell = 0;   // the cell record its file puts it under
		std::uint32_t flags = 0;  // the record flags of the copy that won
	};

	// 1 cell of the plugin files.
	struct Cell
	{
		RE::TESFormID world = 0;  // the worldspace an outdoor cell lies in, 0 for an interior
		bool          interior = false;
		bool          persistent = false;  // a worldspace's persistent cell, which holds its persistent refs whatever their place
	};

	// 1 door with a teleport target: a load door, or 1 end of a pair.
	struct Door
	{
		RE::TESFormID ref = 0;
		RE::TESFormID cell = 0;
		RE::TESFormID target = 0;       // the door it leads to
		RE::TESFormID targetCell = 0;   // the target's cell, 0 when no file holds the target as a door
	};

	// What 1 walk read.
	struct Table
	{
		// The refs the walk's keepBase took, sorted by ref.
		std::vector<Ref> refs;

		// Every cell of every file, the last file's record.
		std::unordered_map<RE::TESFormID, Cell> cells;

		// Every ref with a teleport target, sorted by ref.
		std::vector<Door> doors;

		std::size_t files = 0;      // the active files read
		std::size_t unread = 0;     // active files vanilla gave no copy of, each named in the log
		std::size_t records = 0;    // records met, groups not counted
		double      ms = 0.0;       // the walk's own time

		// The cell a_cell, or nothing.
		[[nodiscard]] const Cell* CellOf(RE::TESFormID a_cell) const;
	};

	// What to read and what to do with it.
	struct Walk
	{
		// Which placed refs the table keeps, by the form type of their base,
		// asked once per base on the walk's thread. Nothing keeps none.
		bool (*keepBase)(RE::ENUM_FORM_ID a_type) = nullptr;

		// The plugin's own readers.
		std::vector<Reader> readers;

		// On the main thread once the walk ended, through F4SE's task queue,
		// with the table. Never when Stop came first.
		std::function<void(std::shared_ptr<const Table>)> done;
	};

	// Starts the walk on a thread of its own. On the main thread, in a
	// feature's Load, once every file has loaded. False with a line in the
	// log when it cannot start: a walk still runs, no thread can be made, or
	// the game version lacks a reader function.
	bool Start(Walk a_walk);

	// Stops a walk that runs and waits for its thread to leave the files, so
	// a feature's Unload can let the forms go. A result still on its way is
	// thrown away. Any time, also with no walk.
	void Stop();

	// Whether a walk runs now.
	[[nodiscard]] bool Running();
}
