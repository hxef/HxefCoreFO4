#pragma once

#include "hxef/Settings.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// Presets, the named sets of settings a plugin's main MCM page picks from,
// for a plugin with Options::presets. Default is the base ini's values with
// the player's changes in the custom ini, listed as Default or under the name
// Options::presetsDefaultName gives it. Every other preset is an ini file in
// the base ini's sections that holds the keys it sets. A shipped or downloaded
// one sits in the MCM_Presets folder beside the base ini, such as
// Data\F4SE\Plugins\CSFT\Config\MCM_Presets, and the library never writes,
// renames or removes a file there. Everything it writes for presets goes in
// its Custom folder: the player's changes to a shipped preset in a file of the
// same name, and a preset of the player's own in a file of its own. A file
// whose name starts with the plugin's name and _, CSFT_Hardcore.ini, lists
// without them, as Hardcore.
//
// The values stack. Default: the base ini, then the custom ini. A shipped
// preset: the base ini, its file, then the player's changes to it. An own
// preset: the base ini, then its file. So a setting a preset leaves out takes
// the base ini's value, and a setting no preset holds, see
// Options::presetsNotHeld, keeps the player's value from the custom ini
// whatever is picked. A preset that changes nothing, such as Vanilla, is a
// shipped file that sets every held setting, or the Default entry under that
// name when the base ini changes nothing.
//
// The custom ini keeps the pick as [Presets] sPreset, Default as sPreset with
// nothing after the =, so a base ini that names a preset never wins over a
// pick of Default at the next start. Nothing goes in a save.
// Files and the main log name presets in English, with " (Custom)" for one
// with changes, and the MCM page shows them in the player's language. What a
// plugin gives: the flag and the 2 tables of Options, and optionally Default's
// name and the list's order there, its shipped files in
// publish/MCM_Presets, and in its language files PRESET_HELP, the help of the
// Preset row, PRESET_ABOUT_DEFAULT, the line under Preset for Default, and
// PRESET_ABOUT_<file name without the prefix> for each shipped file, such as
// PRESET_ABOUT_SUPPLY_LINES for CSFT_Supply_Lines.ini. The rest of the page's
// words are the library's.
namespace hxef::Presets
{
	// Reads the picked preset over what the setting store read from both
	// ini files, once as the game starts, from Settings::Load. Runs before the
	// main log opens, so it logs nothing and keeps its lines for Report.
	void Load();

	// Logs what Load found, once, as the log opens, from Settings::Report.
	void Report();

	// -------------------------------------------------------------------
	// The list
	// -------------------------------------------------------------------

	enum class Kind
	{
		kDefault,
		kOriginal,  // shipped or downloaded, in MCM_Presets
		kOwn,       // saved by the player, in MCM_Presets\Custom
	};

	// 1 entry of the list.
	struct Entry
	{
		std::string           name;  // the file name without .ini, _ shown as a space, or Default's name in English
		std::string           stem;  // the file name without .ini, as sPreset keeps it, empty for Default
		Kind                  kind = Kind::kDefault;
		std::filesystem::path file;         // the preset's own file, empty for Default
		std::filesystem::path changes;      // where changes to it go, empty for an own preset
		std::size_t           changed = 0;  // how many held settings that changes file sets
	};

	// Whether a preset holds a_key under [a_section], in any case: every
	// switch and number but the library's own and those Options names.
	[[nodiscard]] bool Held(std::string_view a_section, std::string_view a_key);

	// Whether 2 file names match as Windows matches them, in any case for
	// every letter (Ä and ä, Д and д).
	[[nodiscard]] bool SameFile(std::wstring_view a_lhs, std::wstring_view a_rhs);

	// a_stem, a file name without .ini, without the <name>_ that starts the
	// name of each preset the plugin ships, so CSFT_Long_Roads lists as Long
	// Roads. <name>_ alone stays. A player's own file loses it too, so a
	// preset saved as CSFT Hardcore Plus lists as Hardcore Plus.
	[[nodiscard]] std::string_view  Unprefixed(std::string_view a_stem);
	[[nodiscard]] std::wstring_view Unprefixed(std::wstring_view a_stem);

	// Default first, then the shipped and own presets in name order, in any
	// case, or in the order Options::presetsOrder gives. Reads both folders
	// each time, so a file added while the game runs shows at the next call.
	// The list is kept, so an index the MCM page sends back means the entry it
	// showed.
	[[nodiscard]] std::vector<Entry> Entries();

	// The picked entry's index in the list Entries gives next. It reads both
	// folders as Entries does but keeps the last list.
	[[nodiscard]] std::size_t Picked();

	// The picked preset's English name without " (Custom)", such as Long
	// Roads.
	[[nodiscard]] std::string PickedName();

	// The picked preset's file name without .ini, empty for Default, as the
	// Settings line prints sPreset.
	[[nodiscard]] std::string PickedStem();

	// Whether the picked preset shows as (Custom): Default or a shipped preset
	// whose changes file sets a held setting.
	[[nodiscard]] bool PickedHasChanges();

	// Whether the picked preset is the player's own.
	[[nodiscard]] bool PickedIsOwn();

	// -------------------------------------------------------------------
	// A preset's description, see About.cpp
	// -------------------------------------------------------------------

	// The line a preset's own file gives under [Presets], which the main MCM
	// page shows under Preset. A changes file's line is never read.
	inline constexpr Settings::Named ABOUT_KEY{ "Presets", "sDescription" };

	// The longest line the page shows under Preset, about what an MCM help
	// holds, so a plugin's own line of up to 120 letters shows whole.
	inline constexpr std::size_t MOST_ABOUT_LETTERS = 120;

	// The picked preset's file name without .ini, empty for Default, its kind
	// and its file's description as written, empty for none.
	struct About
	{
		std::string stem;
		Kind        kind = Kind::kDefault;
		std::string text;
	};
	[[nodiscard]] About PickedAbout();

	// a_text as the page shows it: up to its first byte that is not UTF-8,
	// each control character a space, no space at either end. Past
	// MOST_ABOUT_LETTERS letters it keeps that many, back to the last space
	// past the half when there is one, and ends in "...".
	[[nodiscard]] std::string AboutCut(std::string_view a_text);

	// How a Describe preset ended. The library never writes a file in
	// MCM_Presets, so Default, a shipped and a downloaded preset get no
	// description.
	enum class DescribeEnd
	{
		kKept,
		kRemoved,
		kNotOwn,      // the pick is no preset of the player's own
		kNotWritten,  // its file could not be written
	};

	// Writes a_typed as the picked own preset's description, or removes it
	// when nothing is left after the cleaning. The cleaning is AboutCut's
	// without the cut.
	DescribeEnd Describe(std::string_view a_typed);

	// -------------------------------------------------------------------
	// Where a change goes
	// -------------------------------------------------------------------

	// The file a change to a_key under [a_section] goes in: the custom ini for
	// a setting no preset holds or while Default is picked, else the picked
	// preset's file in the Custom folder.
	[[nodiscard]] std::filesystem::path Target(std::string_view a_section, std::string_view a_key);

	// The value at which a change's line goes from its file, as the MCM page
	// writes it: the picked shipped preset's own value for a held setting,
	// else the base ini's. Nothing for a key that is no switch or number.
	[[nodiscard]] std::optional<std::string> Base(std::string_view a_section, std::string_view a_key);

	// What Keep writes into a_file when it is not there yet: the first line of
	// a changes file, or the whole own preset when its file was removed by
	// hand while it is picked. With a_drop, for Drop, only the latter, since a
	// Drop never makes a changes file. Empty for any other file.
	[[nodiscard]] std::string NewText(const std::filesystem::path& a_file, bool a_drop = false);

	// Whose value stands once a line goes from a_file, as the main log says
	// it: "the preset's" for the picked shipped preset's changes file, else
	// the base ini's, as for the custom ini and an own preset.
	[[nodiscard]] std::string Stands(const std::filesystem::path& a_file);

	// After Keep or Drop on a_file: counts again what the picked preset's
	// changes file sets. True when the picked preset began or stopped showing
	// as (Custom), so the page draws again.
	bool Wrote(const std::filesystem::path& a_file);

	// a_file as the main log names it, from the base ini's folder with /,
	// such as MCM_Presets/Custom/My_Run.ini or CSFT_custom.ini, or by its file
	// name when it is outside that folder.
	[[nodiscard]] std::string LogName(const std::filesystem::path& a_file);

	// The folder of the player's own presets as the page names it, with a
	// backslash between its folders and none at its end, such as
	// Data\F4SE\Plugins\CSFT\Config\MCM_Presets\Custom.
	[[nodiscard]] std::string CustomFolder();

	// -------------------------------------------------------------------
	// What the page does
	// -------------------------------------------------------------------

	// The settings whose value a pick, a reset or a delete changed. The caller
	// has the plugin hear each one, Mcm::Followed, and writes the Settings
	// line after them, Settings::ReportLine(false), so the line shows a
	// number as the plugin holds it. Nothing stands for an action that did
	// nothing, which gets no line.
	using Changed = std::vector<const Settings::Named*>;

	// Picks entry a_index of the last list, rereading its files, and keeps
	// the pick in the custom ini. The caller writes the changes the page
	// still owes first. Nothing for the entry in play and for no such entry.
	[[nodiscard]] std::optional<Changed> Pick(std::size_t a_index);

	// Drops the player's changes to the picked Default or shipped preset.
	// Nothing when it has none or they could not be dropped.
	[[nodiscard]] std::optional<Changed> Reset();

	// Removes the picked own preset's file and picks Default. Nothing when the
	// file could not be removed, and then nothing changes.
	[[nodiscard]] std::optional<Changed> Delete();

	// A save that worked, or what stopped it. A taken name stops nothing: the
	// new preset's name then ends in _2, _3 and so on.
	enum class SaveEnd
	{
		kSaved,
		kNoName,      // the typed name kept no letter or digit
		kNotWritten,  // its file could not be written
	};

	// How a save ended, and the new preset's name as the list shows it, also
	// when its file could not be written. The name is empty for kNoName.
	struct Saved
	{
		SaveEnd     end = SaveEnd::kNoName;
		std::string name;
	};

	// Saves the settings in play as a new own preset named from a_typed, and
	// picks it. a_default is Default's name in the player's language, which a
	// new preset may not take. Nothing changes unless it ends kSaved.
	[[nodiscard]] Saved Save(std::string_view a_typed, std::string_view a_default);
}
