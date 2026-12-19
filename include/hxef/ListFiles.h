#pragma once

#include <RE/Fallout.h>

#include "hxef/Text.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// The lists a mod ships in a folder under Data/F4SE/Plugins/<name>/, such as
// Exclude, 1 form a line:
//
//   MyMod.esp|0x000801
//
// The plugin file is the one that adds the record, and the ID is as FO4Edit
// shows it. For a full plugin file the first 2 digits of an ID, the load order
// slot, never count. For a light plugin file (.esl or ESL flagged), write the
// last 3 digits, such as 801, or the whole ID, such as FE001801. A light
// plugin file's ID that starts with FE counts only its last 3 digits. Any
// other counts its last 6, which work only up to FFF, so 001801 is skipped. A
// list may ask for a word after the ID, as in "MyMod.esp|000801 = raw". A list
// whose lines end at the ID may also take a line that names a form list, as in
// "Fallout4.esm|17C668 = form list", which stands for every form in that list
// (List::formList). A line that starts with ; or # is a comment, and a comment
// may follow the ID or the word. Every fault is a line in the list's log, in
// the main log's words, and nothing throws.
namespace hxef::ListFiles
{
	// What sets 1 list apart.
	struct List
	{
		// The folder's name, in plain ASCII. The main log names a file as
		// "Exclude/MyMod.ini".
		std::string_view folder;

		// What the plugin does when the folder cannot be read, said after
		// "so <name>", such as "leaves no item alone".
		std::string_view unread;

		// The word each line ends in after "=", such as "kind", or empty for
		// a list whose lines end at the ID.
		std::string_view word;

		// Where the list's lines go when it keeps a log of its own, as a
		// trace log of the plugin's. Such a log names a file in Windows'
		// spelling, "Food\MyMod.ini". nullptr for the main log.
		void (*say)(const std::string& a_line) = nullptr;

		// What the log adds after it skips an ID the game made, which lasts
		// 1 save, such as what to name instead. Empty for nothing.
		std::string_view madeHint{};

		// The word that marks a line naming a form list, such as "form list",
		// for a list whose lines end at the ID (word is empty):
		// "Fallout4.esm|17C668 = form list". The reader hands such a line over
		// with Line::list set, and the plugin reads the forms of the list
		// itself, at each read, so a mod that adds to the list is followed. A
		// line whose form is missing or is no form list is a fault. Empty for a
		// list that takes no such line.
		std::string_view formList{};
	};

	// A file's warnings. The first 10 go to the list's log and the rest are
	// only counted.
	class Faults
	{
	public:
		explicit Faults(const List& a_list) :
			_list(a_list)
		{}

		void Add(const std::string& a_line);

		[[nodiscard]] std::size_t Count() const { return _count; }

	private:
		const List& _list;
		std::size_t _count = 0;
	};

	// 1 line whose form is in the load order.
	struct Line
	{
		std::string_view file;    // as the list's log names it
		std::size_t      number;  // the first line is 1
		RE::TESForm&     form;
		std::string_view word;    // trimmed, empty for a list with no word

		// The form list a List::formList line names, the same form as form,
		// or nullptr for any other line.
		const RE::BGSListForm* list = nullptr;
	};

	// 1 line whose plugin file is in the load order but whose form is not
	// loaded, as a ref the game loads only with its cell.
	struct Unloaded
	{
		std::string_view   file;    // as the list's log names it
		std::size_t        number;  // the first line is 1
		const RE::TESFile& plugin;
		std::uint32_t      local;  // its ID in the plugin file, see TESFile.h
		std::string_view   word;   // trimmed, empty for a list with no word
	};

	// What 1 Read found in all files of the folder together: the .ini files
	// it read, the lines the caller took, the lines with a fault (a fault the
	// caller added in its own work and a file or folder it could not read
	// among them), and the lines of plugin files not in the load order, which
	// change nothing. A line with a fault counts once under faults, however
	// many faults it gave, even one the caller took in part.
	struct Tally
	{
		std::size_t files = 0;
		std::size_t lines = 0;
		std::size_t faults = 0;
		std::size_t notLoaded = 0;

		// The lines the read left out, of both kinds. A file or folder that
		// could not be read counts as 1, however many lines it holds.
		[[nodiscard]] constexpr std::size_t Skipped() const noexcept { return faults + notLoaded; }

		// Whether a line about the read has anything to say: a line taken or
		// left out. Files that hold no line say nothing.
		[[nodiscard]] constexpr bool Any() const noexcept { return lines > 0 || Skipped() > 0; }

		constexpr Tally& operator+=(const Tally& a_other) noexcept
		{
			files += a_other.files;
			lines += a_other.lines;
			faults += a_other.faults;
			notLoaded += a_other.notLoaded;
			return *this;
		}
	};

	// Reads every .ini file in a_list's folder in name order. a_line gets each
	// line that names a form and says in the list's log what it does with it.
	// An 8 digit ID that starts with FF is a form the game made, so the log
	// skips its line before it looks for the plugin file. After a file's
	// lines, the log gets its faults past the first 10 and its plugin files
	// missing from the load order, then a_done, when given, gets the file's
	// name for its own summary. Reads nothing while the folder is missing or empty, or
	// before the game data has loaded.
	Tally Read(const List& a_list, const std::function<void(const Line&, Faults&)>& a_line,
		const std::function<void(std::string_view)>& a_done);

	// The same, but a line whose form is not loaded goes to a_unloaded
	// instead of the log's "has no form".
	Tally Read(const List& a_list, const std::function<void(const Line&, Faults&)>& a_line,
		const std::function<void(const Unloaded&, Faults&)>& a_unloaded, const std::function<void(std::string_view)>& a_done);

	// The Tally the last Read of the folder a_folder gave, as List::folder
	// names it, or all 0 before any Read of it.
	[[nodiscard]] Tally Last(std::string_view a_folder);

	// The last Tallies of a_folders added up, for a plugin that says 1 line
	// about all its lists:
	//
	//   constexpr std::array LISTS{ "Exclude"sv, "Wear"sv, "Food"sv };
	//   const auto shows = ListFiles::Last(LISTS).Any();
	[[nodiscard]] Tally Last(std::span<const std::string_view> a_folders);

	// a_line, a line of the plugin's own, in the player's language with the
	// last Tally of a_folder, or of a_folders added up, filled into its
	// slots: {0} the files read, {1} the lines taken, {2} the lines with a
	// fault, {3} the lines of plugin files not in the load order, {4} the
	// lines left out, which is {2} and {3} together, and {5} the main log's
	// file name.
	// In {2} and {4} a file or folder that could not be read counts as 1.
	// Each line takes the slots it needs, so the plugin words its own, such
	// as "{0} .ini lists read, {1} entries, {4} lines skipped. {5} names
	// them." A row of Text::PageLines with its tally set shows it as 1 line
	// of the MCM page.
	[[nodiscard]] std::string Counted(Text::Key a_line, std::string_view a_folder);
	[[nodiscard]] std::string Counted(Text::Key a_line, std::span<const std::string_view> a_folders);

	// The same with a Tally read before, for a caller that picks its line by
	// that Tally, so the line and its numbers come from 1 read.
	[[nodiscard]] std::string Counted(Text::Key a_line, const Tally& a_tally);

	// The ids of the main page's line that counts the folders of
	// Options::listFolders, as the marker "@hxef lists <group>" writes them:
	// the hidden switch, on while their last reads took a line or left one
	// out, and the grey line.
	inline constexpr std::string_view LINES_SHOWN_ID = "lists:Any";
	inline constexpr std::string_view LINES_ID = "lists.line";

	// Words an .ini list's summary and lines share.

	// ": a, b and c" to end a summary's count, ": a" for 1 part, empty for none.
	[[nodiscard]] std::string Joined(const std::vector<std::string>& a_parts);

	// "5 repair levels: 2 by ref ID and 3 by faction", how many a file sets.
	// a_counted words 1 slot's count, such as "2 by ref ID", and is asked only
	// for a slot above 0. a_one and a_many name the total.
	[[nodiscard]] std::string Summary(std::span<const std::size_t> a_counts,
		const std::function<std::string(std::size_t a_slot, std::size_t a_count)>& a_counted, std::string_view a_one, std::string_view a_many);

	// A form the game made, whose ID starts with FF and lasts 1 save. This is
	// for a bare ID. A loaded form asks its own IsCreated().
	[[nodiscard]] bool Made(RE::TESFormID a_id);

	// The plugin file in the load order that adds the record a_id names, by
	// the slot a_id carries. nullptr for a form the game made, or before the
	// game data has loaded.
	[[nodiscard]] const RE::TESFile* PluginOf(RE::TESFormID a_id);

	// a_id inside a_plugin, its last 3 digits for a light plugin file, 6 for
	// any other.
	[[nodiscard]] std::uint32_t LocalOf(const RE::TESFile& a_plugin, RE::TESFormID a_id);

	// The other way: the load order ID of the record a_local names in
	// a_plugin, a_local being its ID inside the file as LocalOf gives it.
	// 0 when a_plugin is not in the load order, or when a_local is past the
	// file's last ID, FFF for a light plugin file and FFFFFF for any other.
	//
	//   ListFiles::LoadOrderId(line.plugin, line.local)  // an Unloaded line's cell
	[[nodiscard]] RE::TESFormID LoadOrderId(const RE::TESFile& a_plugin, std::uint32_t a_local);

	// "Fallout4.esm|002CB9", as a line names a form.
	[[nodiscard]] std::string Spelled(const RE::TESFile& a_plugin, std::uint32_t a_local);
}
