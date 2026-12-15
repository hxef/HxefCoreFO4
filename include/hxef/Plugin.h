#pragma once

#include <RE/Fallout.h>
#include <F4SE/F4SE.h>

#include "hxef/Forms.h"

#include <cstddef>
#include <span>
#include <string>
#include <string_view>

// Hxef Core: what every F4SE plugin of hxef repeats, linked into each DLL. The
// plugin hands Run its plain constants in 1 Options, and defines the tables and
// hooks the library declares, the way it defines Features() in Feature.h. Every
// such function says "Defined by the plugin." above it. One that says
// "Defined by the plugin, optional." has an empty answer of the library's, so
// a plugin defines it only for work or rows of its own. Define a hook by its
// full name, such as std::string hxef::Settings::SettingsLine(), never inside
// a namespace block, so the compiler refuses one that matches no declaration
// and no misspelled hook links the empty answer in silence.
//
// Run walks the plugin's feature rows: Install once after every plugin has
// loaded, Load every time game data has loaded, Unload backward just before a
// full reset deletes every form, and OnMovieLoaded for every menu movie, see
// Feature.h.
namespace hxef::Settings
{
	struct Named;  // Settings.h
}

namespace hxef
{
	// 1 trace log beside the main log, <name>.<file>, such as CSFT.trace.log,
	// see Trace.h. tags are the lines it takes by their tag. The first file of
	// the list also takes every tag no file lists.
	struct TraceFile
	{
		std::string_view                  file;     // "trace.log"
		std::string_view                  label;    // "trace", as the main log names it
		std::size_t                       maxSize;  // moves along at this size within 1 game start
		std::span<const std::string_view> tags{};
	};

	// What a plugin hands Run, all plain constants. Every text is a literal and
	// every span points at a table that lives as long as the game, since the
	// library keeps views of them.
	struct Options
	{
		// The short name: the DLL's, the log's, the MCM page's modName, the
		// start of every line id the page asks for, "CSFT|", and the word the
		// log lines name the plugin by. The main log is <name>.log in
		// Documents\My Games\<save folder>\F4SE\<name>.
		const char* name = nullptr;

		// The 2 ini files, from Fallout 4's folder. The first ships with the
		// plugin. The second holds the player's changes from the MCM page and
		// is made the first time one is kept. Literals, since CommonLibF4's
		// setting store keeps only a view of what it is handed.
		const char* baseIni = nullptr;  // "Data/F4SE/Plugins/CSFT/Config/CSFT.ini"
		const char* userIni = nullptr;  // "Data/F4SE/Plugins/CSFT/Config/CSFT_custom.ini"

		// The language files' folder, from Fallout 4's folder, ending in a slash.
		// <textFolder><code>.ini holds the plugin's lines and the library's,
		// see Text.h.
		std::string_view textFolder{};  // "Data/F4SE/Plugins/CSFT/Translations/"

		// The main log moves along at this size within 1 game start, a guard
		// against a runaway log.
		std::size_t logSize = 2 * 1024 * 1024;

		// The trace logs, see Trace.h, and the tags that write nothing while
		// they flood. Empty for a plugin with no trace logs. At most 8, the
		// rest never open.
		std::span<const TraceFile>        traceFiles{};
		std::span<const std::string_view> quietTags{};

		// More logs beside the main log that keep the game starts before, each
		// by what replaces the main log's extension, "papyrus.log" for
		// CSFT.papyrus.log. The plugin opens each itself through
		// Log::OpenFile, and as the main log opens their numbered files past
		// iLogFiles are removed with its own, see Log.h. Empty for none.
		std::span<const std::string_view> otherLogs{};

		// The block of executable memory near the game that patched calls jump
		// through. Each hooked call takes 14 bytes, or 8 for a call through a
		// pointer, so it is the hooks times 14 with room to spare.
		std::size_t trampolineSize = 1024;

		// Whether the message box movie measures the rows of the plugin's
		// boxes, so Box::RowRoom narrows to a row field that a row passed. Off,
		// no box is measured and RowRoom stays the room of vanilla's row field.
		bool boxRowRoom = false;

		// Whether the plugin's MCM page has text fields or dropdown lists of
		// its own, so the library also wraps MCM's GetModSettingString,
		// SetModSettingString and GetListFromForm and answers them from the
		// plugin, see Mcm::PluginString. Off, MCM keeps those 3 as they are,
		// but for a plugin with presets, whose rows need them.
		bool mcmTexts = false;

		// The ini section whose keys Settings::Drop takes out of a file with no
		// line in the main log, since the plugin's own lines say what that
		// did, as for a pick the plugin keeps there. Empty for none.
		std::string_view quietDrops{};

		// Whether the plugin's main page has the Preset rows, named sets of
		// its settings the player picks from, see hxef/Presets.h. Off, the
		// library reads no preset and answers no preset row.
		bool presets = false;

		// What no preset holds beside the library's own, which are [Log],
		// [Presets], the master switch and the lock switch: whole sections,
		// such as { "HUD" }, and single settings, such as a menu's look. Every
		// other switch of EverySwitch and number of Numbers is held, so a
		// setting added later is held unless it is named here. Empty for a
		// plugin whose every other setting is a rule.
		std::span<const std::string_view>       presetsNotHeldSections{};
		std::span<const Settings::Named* const> presetsNotHeld{};

		// The name of the Default entry, the base ini with the player's
		// changes, as the list and the main log show it, the same in every
		// language as a shipped preset's name, such as "Vanilla" for a plugin
		// whose base ini changes nothing. Its grey line stays the plugin's
		// PRESET_ABOUT_DEFAULT. Empty for Default, in the player's language on
		// the page.
		std::string_view presetsDefaultName{};

		// The order the list shows the shipped presets in, each by the name it
		// lists under, with the Default entry's name for its place, such as
		// { "Scarce", "Vanilla", "Plentiful" }. Every other entry follows in
		// name order, the player's own among them. Default comes first when
		// the order leaves it out. Empty for Default first, then every other
		// entry in name order.
		std::span<const std::string_view> presetsOrder{};

		// The list folders of the plugin's that the main page's line counts
		// together, each as ListFiles::List::folder names it, such as
		// { "Exclude" }. With them the marker "@hxef lists <group>" of
		// config.json shows "List files read: 2, entries: 131." while their
		// last reads took a line or left one out, and the library answers its
		// hidden switch lists:Any and its line lists.line, see
		// xmake/texts.lua. A PageLines row of the plugin's with the id
		// lists.line still wins. Empty for a page with no such line.
		std::span<const std::string_view> listFolders{};

		// Whether every number is held within its MCM row's ends in memory,
		// as Settings::HoldInRange does, so a number typed past an end in an
		// ini, a preset file or a script reads as that end: once as Run ends,
		// with the Settings line again when it held any, and at each change
		// the plugin's Mcm::Followed hears, just before it. The ini files keep
		// what was typed. Off, nothing is held but by the plugin's own call.
		bool holdNumbers = false;

		// What the plugin says a failed menu movie costs it, each the end of
		// a main log line after "so ", without the full stop. Each names all
		// that is lost, the library's part too. Empty for the library's words.
		//
		// menusCost ends the error when F4SE cannot add the plugin to Fallout
		// 4's menus, "<name>'s settings page cannot answer" when empty.
		// boxCost ends the 2 warnings when the message box movie has no stage
		// for the frame listener or refuses it, "<name>'s boxes start on
		// their first row, and a message box mod can draw them see-through
		// or answer them with the press that opened them" when empty.
		std::string_view menusCost{};
		std::string_view boxCost{};
	};

	// Starts the plugin, called from F4SE_PLUGIN_LOAD: the settings, the
	// trampoline, the main log and the trace logs, the version line, the
	// unknown game check, the Settings line, the listener for F4SE's messages
	// and the 1 registration for the menu movies. False when the plugin must
	// stay off, which F4SE_PLUGIN_LOAD then returns. The plugin's own load work,
	// such as a Papyrus bind, follows a true.
	bool Run(const F4SE::LoadInterface* a_f4se, const Options& a_options);

	// The Options handed to Run, and their short name.
	[[nodiscard]] const Options& Given();
	[[nodiscard]] std::string_view Name();

	// The plugin's version as F4SE has it, 1.0.0.
	[[nodiscard]] std::string PluginVersion();

	// The name of the save an F4SE kPreLoadGame, kPreSaveGame, kPostSaveGame
	// or kDeleteGame message is about, as F4SE hands it over with its length:
	// up to its first 0 and at most 260 bytes, or "an unnamed save" when it
	// hands none or for any other message. It points into F4SE's message, so
	// it lives only while the message is handled.
	[[nodiscard]] std::string_view SaveName(const F4SE::MessagingInterface::Message& a_msg);

	// Before or after the library's own work for an F4SE message.
	enum class Moment
	{
		kBefore,
		kAfter,
	};

	// Defined by the plugin, optional. Called for every F4SE message twice,
	// before and after the library's own work for it: the Install walk at
	// kPostPostLoad, the Unload and Load walks at kGameDataReady, the recheck
	// at a load or a new game.
	void OnMessage(const F4SE::MessagingInterface::Message& a_msg, Moment a_moment);

	// Defined by the plugin, optional. Called twice as a save loads or a new
	// game begins, at kPostLoadGame and kNewGame: kBefore after the main log's
	// line that says so and before the recheck of every patch, kAfter after the
	// recheck and before the Settings line. So work that the recheck must see
	// goes before it, and work whose result the Settings line names goes after
	// it.
	void OnLoadRecheck(const F4SE::MessagingInterface::Message& a_msg, Moment a_moment);

	// Defined by the plugin, optional. Called each time the main menu opens
	// after game data has loaded, in the 1 F4SE task the opening queues, after
	// the main log's line "The main menu has opened." and the MAINMENU mark of
	// the trace logs. Work that must be done before any task runs goes in a
	// sink of the plugin's own, added in its OnMessage at kGameDataReady with
	// kBefore, which then comes before the library's.
	void OnMainMenu();
}
