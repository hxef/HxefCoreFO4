#pragma once

#include "hxef/Plugin.h"

#include "hxef/Settings.h"
#include "hxef/Text.h"

#include <array>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// The settings page in the Mod Configuration Menu. MCM builds its pages in the
// pause menu's movie from Data\MCM\Config\<name>\config.json and asks its code
// object, root.mcm, for every value, every change and, for an entry marked
// textFromFormName, every line of text. The library puts its own functions on
// root.mcm in front of MCM's, moving MCM's to <name>_<function>, answers what
// is the plugin's from Settings, Text and the plugin's hooks below, and passes
// the rest on, so 2 plugins of the library wrap MCM one over the other. A
// plugin's own numbers, text fields and lists with no setting behind them, and
// its work on its page each frame, come from the hooks below. A line
// the page asks for has the id "<name>|<id>". A part left to another mod shows
// as a grey line at the top of its block, see Notes.cpp, or in the list on the
// main page, the one config.json's content holds, see TopList.cpp. The main
// page can also show the library's version line, Log detail and Log files
// kept, see Text::MenuLine, and the Lock settings button below.
//
// A change applies on the spot. Once it has stood for half a second it is
// written into the custom ini, or the file PluginDestination names, on the
// next frame of the main or pause menu, so a change the game quits or crashes
// before is lost from the file.
namespace hxef::Mcm
{
	// Hooks MainMenu.swf, which the main and pause menus share, and ignores
	// every other movie. The plugin gives it a row of its Features:
	// { .name = "MCM page", .OnMovieLoaded = hxef::Mcm::OnMovieLoaded }. A
	// plugin with a lock switch also runs Box::Install there, with a part
	// for its places, see hxef/Box.h.
	void OnMovieLoaded(Scaleform::GFx::Movie& a_movie, std::string_view a_file);

	// A hidden switch that hides rows while a setting makes them moot, as a
	// switch that is off hides the rows under it, or while a few settings are.
	// Each has config.json's refreshMenu, so the rows hide and come back as it
	// moves. rows are the settings of the rows it hides, as many as it has,
	// which their block's note leaves out too. A row on 2 hides shows only
	// while both do, as config.json joins their numbers with AND. MCM asking
	// for a hide puts the left list's highlight back on the open page, with a
	// trace line, unless keepsPage is false, so a plugin's own hidden switch
	// that never did that hides its rows here too and keeps its trace words.
	struct Hide
	{
		std::string_view                         id;
		bool                                     (*shows)();
		std::span<const Settings::Named* const> rows;
		bool                                     keepsPage = true;
	};

	// The rows of a hide, for its table, a list that lives as long as the
	// game: HideRows<&Settings::iSaveWait, &Settings::iSaveHealth>.
	template <auto... Rows>
	inline constexpr std::array<const Settings::Named*, sizeof...(Rows)> HideRows{ Rows... };

	// Defined by the plugin, optional. Every hide of its pages, such as
	// { "iSaves:Wait", [] { return Settings::iSaves.GetValue() != 2; }, HideRows<&Settings::iSaveWait> }.
	[[nodiscard]] std::span<const Hide> Hides();

	// The hide a_id names, or nullptr.
	[[nodiscard]] const Hide* HideOf(std::string_view a_id);

	// A button of the plugin's pages. Its CallExternalFunction runs
	// f4se.plugins["<the plugin's F4SE name>"].<id>() in MCM's movie, the
	// object F4SE gives the plugin there, which the library puts 1 function a
	// button on. id is also the id of the button's name line, ResetVanilla,
	// and with Text::MENU_HELP of its help line. press runs as the button is
	// clicked and writes its own trace line, since the library writes none
	// for a press. A press that should ask first opens its own box. While the
	// settings are locked every button is refused, see the Lock settings
	// button below.
	struct Button
	{
		std::string_view id;
		Text::Key        name;
		Text::Key        help;
		void             (*press)();
	};

	// Defined by the plugin, optional. Every button of its pages, the same
	// table every time, since a press finds its button by its place in it.
	// Empty for none.
	[[nodiscard]] std::span<const Button> Buttons();

	// Puts 1 function for each of Buttons on a_plugin, F4SE's object for the
	// plugin in MainMenu.swf, and the Lock settings button's, with a warning
	// once when one cannot be put there. Movies calls it as that movie loads.
	void AddButtons(Scaleform::GFx::Movie& a_movie, Scaleform::GFx::Value& a_plugin);

	// The Lock settings button, for a plugin with a lock switch, see
	// Settings::LockSwitch. config.json names it as a button whose function
	// is LockSettings, with the lines <name>|LockSettings and
	// <name>|LockSettings.help, and the grey line <name>|LockSettings.line
	// that stands in place of the main page's buttons while locked. The
	// hidden switch LockSettings:Open is on while unlocked and LockSettings:Shut
	// while locked, for the groups of the buttons and of the line. A press asks
	// first in vanilla's box, which starts on CANCEL, and LOCK writes the
	// switch into the custom ini at once and locks the session. While locked
	// the library refuses every change from the page but those of Log detail,
	// Log files kept and bTraceLogs, when EverySwitch lists it, and every
	// button, with 1 debug line each, and the rows of the plugin's other pages
	// show greyed, at half alpha, and take no click and no Left, Right or
	// Enter. The main page is never shut, so a plugin puts no setting there
	// but these 3 and the rows config.json hides while locked. The lines
	// are the library's, in its lang files, see Text::MenuLock.

	// Defined by the plugin, optional. Its own answers: whether a hidden switch
	// of a_id shows, asked before the library's, and the words of the line
	// a_id, asked after a grey row's and a button's, each nothing for an id the
	// plugin leaves to the library. The words are html, as MCM draws every
	// line, so the plugin escapes its own text, see Flash::HtmlEscaped.
	[[nodiscard]] std::optional<bool>        PluginShows(std::string_view a_id);
	[[nodiscard]] std::optional<std::string> PluginText(std::string_view a_id);

	// Defined by the plugin, optional. Called after the page changed
	// a_setting's value, for what the game keeps worked out from it. With
	// Options::holdNumbers a number is held within its row's ends first.
	void Followed(const Settings::Named& a_setting);

	// Where a change from the page goes instead of the custom ini, as a plugin
	// with presets keeps a change to a preset's setting in the preset's own
	// file.
	struct Destination
	{
		std::filesystem::path file;       // the file the key's line goes in
		std::string           fallback;   // the value at which the line goes from that file instead, as the ini writes it
		std::string           first;      // what the file starts from when it is not there and the line goes in, see Settings::Keep
		std::string           firstDrop;  // the same when the line goes from it, see Settings::Drop
		std::string           stands;     // whose value stands once the line goes, as the main log names it, see Settings::Drop
	};

	// Defined by the plugin, optional. Where the change of a_key under
	// [a_section] goes, asked as it is written. a_fallback is the value at
	// which its line goes from the custom ini, the base ini's. Nothing keeps it
	// in the custom ini at a_fallback. Not asked for a plugin with presets,
	// whose changes go where the pick says, see Presets::Target. Called while
	// the owed changes are written, so it never calls WriteOwed.
	[[nodiscard]] std::optional<Destination> PluginDestination(std::string_view a_section, std::string_view a_key, std::string_view a_fallback);

	// Defined by the plugin, optional. Called after each change was written, or
	// failed to be, into a_file, the custom ini or the file PluginDestination
	// named. True when the page must be drawn again, as when the write changed
	// what a row of the page shows. Called while the owed changes are written,
	// so it never calls WriteOwed.
	[[nodiscard]] bool PluginWrote(const std::filesystem::path& a_file);

	// Defined by the plugin, optional. The number the page shows for a_id,
	// asked before any setting's, as a whole number or a float as the row asks:
	// a slider shown from another point than its setting's, or a list's pick
	// with no setting behind it. Nothing for an id the plugin leaves to the
	// library. An id it answers with no setting behind it is its own, so a
	// change of it goes to PluginSet whole. It is asked again at each such
	// change to learn that, so it answers every time and cheaply.
	[[nodiscard]] std::optional<double> PluginValue(std::string_view a_id);

	// Defined by the plugin, optional. A change of the number a_id from the
	// page, a_value as the page sent it, asked once the lock let it through.
	// For a setting: change a_value or not and return nothing, and the library
	// sets it. Return true or false and the library sets nothing and answers
	// the page with it. For a number of the plugin's own, see PluginValue, the
	// answer is the page's, false for nothing.
	[[nodiscard]] std::optional<bool> PluginSet(std::string_view a_id, double& a_value);

	// Defined by the plugin, optional. Its work on a_entries, MCM's rows of the
	// open page, every frame while a page of the plugin's shows, such as the
	// live ends of a slider or the words of a row. True when it changed a row,
	// so the list is drawn again. It runs while the settings are locked too,
	// since it changes no setting.
	bool PluginPageWork(Scaleform::GFx::Value& a_entries);

	// Writes a_html as the words of the text row of a_entries whose
	// config.json id is a_id, when the row reads otherwise. MCM asks a text
	// row's words only as it builds the page, so a line that changes while
	// the page shows, such as a grey line that follows a slider, is written
	// this way from PluginPageWork each frame. True when it wrote, which
	// PluginPageWork then returns so the list is drawn again. False for a page
	// without the row.
	bool RowText(Scaleform::GFx::Value& a_entries, std::string_view a_id, std::string_view a_html);

	// Defined by the plugin, optional. Its text fields and dropdown lists,
	// asked only while Options::mcmTexts is on: the text a_id's field opens
	// with, the text typed into it once Enter is pressed, and the entries of
	// the list a_id, which config.json names as <name>|<id>. Nothing for an id
	// the plugin does not know. A field PluginString answers is the plugin's,
	// and while the settings are locked a typed text is refused before
	// PluginSetString sees it, see the Lock settings button above. The answer
	// to a typed text is the page's, false for nothing.
	[[nodiscard]] std::optional<std::string>              PluginString(std::string_view a_id);
	[[nodiscard]] std::optional<bool>                     PluginSetString(std::string_view a_id, std::string_view a_typed);
	[[nodiscard]] std::optional<std::vector<std::string>> PluginList(std::string_view a_id);

	// Writes every change still owed at once, before an action that reads the
	// custom ini, so a setting made a moment before lands in it. a_what names
	// the action in the trace line.
	void WriteOwed(std::string_view a_what);

	// Has the frame listener ask MCM to draw its page again on the next
	// frame, see RefreshMcm in Layout.cpp.
	void RefreshSoon();
}
