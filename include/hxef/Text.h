#pragma once

#include "hxef/Settings.h"

#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// The sentences the plugin and the library put on the screen and in the log,
// by key. 2 key tables: the plugin's, 1 key per line of its
// publish/Translations/en.ini, and the library's own, 1 per line of
// lang/en.ini in Hxef Core, which say what is left to other mods and fill a
// main page. A plugin with presets has a third, the library's lines of the
// Preset rows in lang/presets/en.ini. The build writes each table's keys and English from its en.ini,
// see xmake/texts.lua.
//
// The player's language comes from sLanguage in their Fallout4.ini. Both
// tables' lines are read from 1 file, <Options::textFolder><code>.ini, which
// the plugin's build joins with texts.join, with the English compiled in for
// any line it lacks, see Translations.cpp.
namespace hxef
{
	enum class Part : std::uint8_t;   // Parts.h
	enum class Piece : std::uint8_t;  // Parts.h
	struct SettingLink;               // Parts.h

	namespace Patch
	{
		struct Owner;   // Patch/Patch.h
		struct Loss;    // Patch/Report.h
		struct Effect;  // Patch/Report.h
	}
}

namespace hxef::Text
{
	// Which en.ini a key is a line of: the plugin's, the library's, or the
	// library's lang/presets, whose lines only a plugin with
	// Options::presets ships and reads.
	enum class Table : std::uint8_t
	{
		kPlugin,
		kCore,
		kPresets,
	};

	// 1 line of the language files, by its place in its en.ini.
	struct Key
	{
		std::uint16_t index;
		Table         table = Table::kPlugin;
	};

	// A line's key as en.ini names it, and its English.
	struct EnglishLine
	{
		std::string_view name;
		const char*      text;
	};

	// Defined by the plugin. Every line of its en.ini in order, ENGLISH of the
	// Keys.h its build writes.
	[[nodiscard]] std::span<const EnglishLine> PluginEnglish();

	// Lets the library read the language files, once game data is ready, and
	// reads the player's now, so the main log names it as the game starts.
	// Before this every line is English. A later change of sLanguage reads
	// that language's files the first time a line is needed. Run calls it
	// before the Load walk.
	void Load();

	// The line in the player's language, or the English one. It lasts as long
	// as the game, so a caller may keep it. See Translations.cpp.
	[[nodiscard]] const char* Pick(Key a_key);

	// False only when a language file lacks a_key. A file from an older
	// version of the plugin may lack a newer key, and then Pick gives the
	// English line among the file's own. An English game or a language the
	// plugin has no file for gives true, since every line is English there.
	[[nodiscard]] bool Translated(Key a_key);

	// The line in English, for the log, which never reads a language file.
	[[nodiscard]] const char* InEnglish(Key a_key);

	// The key a_table's en.ini names a_name, in any case, or none.
	[[nodiscard]] std::optional<Key> KeyOf(std::string_view a_name, Table a_table);

	// That line with a_args filled into its {0} {1} slots. The arguments are
	// taken by reference because std::make_format_args wants lvalues. A
	// language file's line has the English slots or is not used, so this
	// never throws.
	template <class... T>
	[[nodiscard]] std::string Say(Key a_key, const T&... a_args)
	{
		return std::vformat(Pick(a_key), std::make_format_args(a_args...));
	}

	// Who reads a line: the player on the MCM page, in their language, or the
	// main log, in English with every piece named. PartLogName and the English
	// lines never ask the language setting, so they are safe during install and
	// under a lock.
	enum class Out
	{
		kPage,
		kLog,
	};

	// The line a_out reads: the player's, or the English one.
	[[nodiscard]] const char* PickFor(Key a_key, Out a_out);

	template <class... T>
	[[nodiscard]] std::string SayFor(Out a_out, Key a_key, const T&... a_args)
	{
		return std::vformat(PickFor(a_key, a_out), std::make_format_args(a_args...));
	}

	// -------------------------------------------------------------------
	// The MCM page's lines
	// -------------------------------------------------------------------

	// One option of the MCM page: the setting it changes, its name and the
	// help line under it. The key is read from the setting when asked, so a
	// table does not depend on which file is set up first. A feature switch
	// with no name of its own takes the name of the part it stands for, see
	// PartOf in Feature.h. A name has no comma, since the grey lines list
	// names.
	struct MenuRow
	{
		const Settings::Named* setting;
		std::optional<Key>     name;
		Key                    help;
	};

	// Defined by the plugin, optional. Every option of its page, in the ini's
	// order.
	[[nodiscard]] std::span<const MenuRow> MenuRows();

	// A line of the page with no setting behind it, such as the grey line at
	// the top of a page or a section title, by its id in config.json without
	// <name>|. With tally, the folders of list files as ListFiles::List names
	// them, a list that lives as long as the game, its line is filled with
	// what the last reads of those lists found together, see
	// ListFiles::Counted. While they left lines out, tallySkipped is the line
	// in its place, when given, so 1 line can end at the count and the other
	// can name the log. A row that shows only while there is something to
	// say takes a hide whose shows asks ListFiles::Last(folders).Any(). With
	// grey the line is drawn in the grey of the library's own grey rows, for
	// a line that tells and sets nothing.
	struct PageLine
	{
		std::string_view                  id;
		Key                               line;
		std::span<const std::string_view> tally{};
		std::optional<Key>                tallySkipped{};
		bool                              grey = false;
	};

	// Defined by the plugin, optional. Every such line of its pages, such as
	// { "Saving", SAVING_TITLE }, { "Containers.line", CONTAINERS_LINE } or
	// { "lists.line", LISTS_LINE, LISTS, LISTS_SKIPPED_LINE, true }, with
	// constexpr std::array LISTS{ "Exclude"sv, "Wear"sv }.
	[[nodiscard]] std::span<const PageLine> PageLines();

	// What a help line's id adds to its setting's key on the MCM page.
	inline constexpr std::string_view MENU_HELP = ".help";

	// A line of the MCM page by its id: a setting's key for its name, the key
	// and MENU_HELP for its help, a PageLines id for its line or section
	// title. Empty for an id it does not know. Each row of MenuRows
	// points at its setting and takes
	// the key from it. Then the library's own lines of a main page, for an id
	// the plugin's tables lack: version for "CSFT 1.0.0 on Fallout 4
	// 1.11.240", Log for the Log title, sLogLevel for the name and help of the
	// stepper iLogLevel:Log, iLogFiles for those of the slider
	// iLogFiles:Log, both of which Mcm/Bridge.cpp answers, and lists.line
	// for the list files line of Options::listFolders.
	[[nodiscard]] std::string MenuLine(std::string_view a_id);

	// The lines of the Lock settings button, see Mcm.h: its name and help, the
	// question of its box, the box's button that locks, and the grey line that
	// stands in place of the main page's buttons while locked. Each names the
	// custom ini and the lock switch's key. Empty for a plugin with no lock
	// switch.
	enum class LockLine
	{
		kName,
		kHelp,
		kBox,
		kButton,
		kLine,
	};

	[[nodiscard]] std::string MenuLock(LockLine a_line);

	// A part's name, "Manual and quick saves", in the player's language, see
	// Parts in Parts.h. Empty for none and from TraceFrom on.
	[[nodiscard]] std::string PartName(Part a_part);

	// The same in English, for the log.
	[[nodiscard]] std::string_view PartLogName(Part a_part);

	// A setting's English name for the log, its key where MenuRows has no name
	// for it.
	[[nodiscard]] std::string SettingLogName(const Settings::Named& a_setting);

	// -------------------------------------------------------------------
	// What is left to other mods, in the library's own keys
	// -------------------------------------------------------------------

	// One piece's name, or the phrase a setting's sentence uses for it, see
	// Parts.h. Pieces that share a name share its key. A name stands alone in
	// brackets after its part's name, "Manual and quick saves (quicksave
	// key)", and in a list after "Still works:", so it has no comma and
	// needs no capital.
	struct PieceWords
	{
		Piece piece;
		Key   words;
	};

	// Defined by the plugin, optional. The names of its pieces shown by a name
	// of their own, and the phrases a setting's sentence says in place of a
	// piece's name, after "no effect on" and after "Still changes" or "Still
	// works for". Either may be empty.
	[[nodiscard]] std::span<const PieceWords> PieceNameRows();
	[[nodiscard]] std::span<const PieceWords> PiecePhrases();

	// A sentence of its own for a setting while a side piece of it is off, said
	// in place of naming the piece.
	struct SideLine
	{
		Piece piece;
		Key   line;
	};

	// Defined by the plugin, optional. Empty for none.
	[[nodiscard]] std::span<const SideLine> SideLines();

	// The grey lines of the MCM page about a part with pieces off, 1 a cause,
	// the last saying what still works: "Manual and quick saves (quicksave
	// key): off, left to SomeMod.dll. Still works: pause menu.", for a switch
	// that went off with a part it rides on "...: off, since ... is left to
	// ...", "...: off, as this game version (1.11.191) is not supported." or
	// on OG "...: off on this game version (1.10.163)."
	[[nodiscard]] std::vector<std::string> PartLines(const Patch::Loss& a_loss, Out a_out = Out::kPage);

	// A part with the pieces of it that are off, "Manual and quick saves
	// (quicksave key)", or the part alone when they are all of it. Then the
	// pieces alone, "doors, waiting".
	[[nodiscard]] std::string PartPieces(Part a_part, std::span<const Piece> a_pieces, Out a_out = Out::kPage);
	[[nodiscard]] std::string PieceNames(std::span<const Piece> a_pieces, Out a_out = Out::kPage);

	// The lines of a setting with some pieces off: "Health from: no effect on
	// quicksave key for now. Still changes pause menu.", and
	// the SideLine of a side piece that is off. Empty while it works in full or
	// is idle. a_named are pieces a part line on the page names as off, in this
	// note or another block's, which the page leaves out, with no sentence when
	// none is left.
	[[nodiscard]] std::vector<std::string> SettingLines(const SettingLink& a_link, const Patch::Effect& a_effect,
		Out a_out = Out::kPage, std::span<const Piece> a_named = {});

	// The line a block of the page ends with, "No effect for now: Wait between
	// manual saves."
	[[nodiscard]] std::string MenuNoEffect(std::span<const std::string> a_names, Out a_out = Out::kPage);

	// The list at the top of a plugin's main page: its first line, shown while
	// a mod has a part, 1 line per mod with the parts it has, "Left to
	// SomeMod.dll: Manual and quick saves (quicksave key), Autosaves.", and the
	// line that ends a list too long to show whole.
	[[nodiscard]] std::string MenuTopIntro();
	[[nodiscard]] std::string MenuTopOwner(const Patch::Owner& a_owner, std::span<const std::string> a_parts);
	[[nodiscard]] std::string MenuTopMore(std::size_t a_count);

	// The help line under every grey row, and the one shown instead while
	// only this game version keeps parts off and no mod has any, which on
	// OG says those parts do not work there.
	[[nodiscard]] std::string MenuNoteHelp();
	[[nodiscard]] std::string MenuVersionHelp();

	// "CSFT.log names the rest.", the last line of a grey row cut to fit the
	// page.
	[[nodiscard]] std::string MenuNoteRest();

	// "A, B and C" in the player's language, or in English for the log.
	[[nodiscard]] std::string List(std::span<const std::string> a_items, Out a_out = Out::kPage);

	// "A, B, C". Then "Still works: A.", or on the page "The rest still
	// works." past 3 pieces, and 2 sentences on 1 line.
	[[nodiscard]] std::string Commas(std::span<const std::string> a_items, Out a_out);
	[[nodiscard]] std::string StillWorks(std::span<const Piece> a_works, Out a_out);
	[[nodiscard]] std::string Sentences(std::string_view a_first, std::string_view a_second, Out a_out);

	// The language the player's lines are in: sLanguage lowercased, "en"
	// before Load, and the LineWidth and RowLines the [Layout] of the
	// library's file sets, 0 where it sets none. See Mcm/Fit.cpp.
	struct Layout
	{
		std::string_view code;
		std::size_t      lineWidth = 0;
		std::size_t      rowLines = 0;
	};

	[[nodiscard]] Layout LayoutNow();
}
