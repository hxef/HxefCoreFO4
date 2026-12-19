#pragma once

#include "hxef/Plugin.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// What the files of the folder share. Private to this folder.
namespace hxef::Mcm
{
	using Params = Scaleform::GFx::FunctionHandler::Params;

	// The plugin's answers on root.mcm, in Bridge.cpp, each for a call that is
	// the plugin's, whose mod is Name(), the modName of config.json, which
	// MCM also puts on every entry of the plugin's pages. a_id is a value's
	// id, iSaves:Saving or a hidden one of Hides, or for GetFullName a line's
	// id, iSaves or iSaves.help.
	void GetBool(const Params& a_params, std::string_view a_id);
	void GetInt(const Params& a_params, std::string_view a_id);
	void GetFloat(const Params& a_params, std::string_view a_id);
	void SetBool(const Params& a_params, std::string_view a_id);
	void SetInt(const Params& a_params, std::string_view a_id);
	void SetFloat(const Params& a_params, std::string_view a_id);
	void GetFullName(const Params& a_params, std::string_view a_id);

	// The text fields and lists of the plugin, only while Options::mcmTexts
	// is on, from PluginString, PluginSetString and PluginList, in Bridge.cpp.
	// a_id of GetList is a line's id, as for GetFullName.
	void GetString(const Params& a_params, std::string_view a_id);
	void SetString(const Params& a_params, std::string_view a_id);
	void GetList(const Params& a_params, std::string_view a_id);

	// How an answer is handed back, in Bridge.cpp: a value, a text, which the
	// movie gets a copy of, and the warning for an id the plugin does not
	// know, said once for each.
	template <class T>
	void Answer(const Params& a_params, T a_value)
	{
		if (a_params.retVal) {
			*a_params.retVal = a_value;
		}
	}

	void AnswerText(const Params& a_params, const std::string& a_text);
	void Unknown(std::string_view a_id);

	// The name or the help of a button of Buttons, as html, by the line's id,
	// ResetVanilla or ResetVanilla.help, or nothing for any other id, in
	// Buttons.cpp.
	[[nodiscard]] std::optional<std::string> ButtonText(std::string_view a_id);

	// Notes a change from the page that the custom ini does not have yet, in
	// Mcm.cpp, see Settings::UserFile. a_before is kept from the first change
	// still owed, so a dragged slider is 1 write and 1 change line. a_default
	// is the value at which the key's line goes from the file instead, the
	// base ini's.
	void Owe(std::string_view a_section, std::string_view a_key, std::string_view a_before, std::string_view a_now, std::string_view a_default);

	// Puts MCM's settings list in None mode while a page of the plugin's
	// shows, and back once another page shows, and hides the plugin's pages
	// in the left list while its master switch is off, in Layout.cpp. Called
	// every frame of the main or pause menu.
	void Layout(Scaleform::GFx::Movie& a_movie);

	// Puts MCM's left list highlight back on the open page of the plugin's
	// when the mouse left it on another page name, in Layout.cpp. Called as
	// MCM asks for a_id, an id of Hides.
	void KeepOpenPage(Scaleform::GFx::Movie* a_movie, std::string_view a_id);

	// Has MCM read every row again and draw the open page, as a row with
	// refreshMenu does, with the highlight put back first as above. Nothing
	// while MCM is not open, in Layout.cpp.
	void RefreshMcm(Scaleform::GFx::Movie& a_movie);

	// Gives the highlight back to the page name a put back took it from
	// while the pointer is still on it, so a press there opens that page, in
	// Layout.cpp. Called every frame of the main or pause menu, the frame
	// after the refresh.
	void GiveHoverBack(Scaleform::GFx::Movie& a_movie);

	// The main or pause menu's clip of menus, _root.Menu_mc, which MCM's menu
	// is a child of, or a value that is no object, in Mcm.cpp.
	[[nodiscard]] Scaleform::GFx::Value Menus(Scaleform::GFx::Movie& a_movie);

	// MCM's clips, in Layout.cpp, each a value that is no object while MCM is
	// not open: its menu among the children of a_menus, _root.Menu_mc, its
	// settings list, the left list of page names in a_mcm, MCM's menu, and
	// the left list's entry at a_at, nothing past its ends.
	[[nodiscard]] Scaleform::GFx::Value McmMenu(Scaleform::GFx::Value& a_menus);
	[[nodiscard]] Scaleform::GFx::Value SettingsList(Scaleform::GFx::Value& a_menus);
	[[nodiscard]] Scaleform::GFx::Value LeftList(const Scaleform::GFx::Value& a_mcm);
	[[nodiscard]] Scaleform::GFx::Value PageAt(const Scaleform::GFx::Value& a_pages, double a_at);

	// The Lock settings button, in Lock.cpp, see Mcm.h. LockShows answers
	// the hidden switches LockSettings:Open and LockSettings:Shut, LockText
	// the lines LockSettings, LockSettings.help and LockSettings.line, as
	// html, each nothing for any other id or for a plugin with no lock
	// switch. AddLock puts the button's function on a_plugin, as AddButtons
	// does.
	[[nodiscard]] std::optional<bool>        LockShows(std::string_view a_id);
	[[nodiscard]] std::optional<std::string> LockText(std::string_view a_id);
	void                                     AddLock(Scaleform::GFx::Movie& a_movie, Scaleform::GFx::Value& a_plugin);

	// Every change the plugin's Followed hears goes through this, in
	// Held.cpp: a number is held within its row's ends first when
	// Options::holdNumbers is on, then Followed hears it.
	void HoldAndFollow(const Settings::Named& a_setting);

	// The main page's line that counts the .ini lists of
	// Options::listFolders, in Lists.cpp: what its hidden switch lists:Any
	// says, nothing for any other id or a plugin with no such folders, and
	// whether a_id is that line, drawn grey, unless a line of the plugin's
	// own PageLines has its id.
	[[nodiscard]] std::optional<bool> ListsShows(std::string_view a_id);
	[[nodiscard]] bool                ListsGrey(std::string_view a_id);

	// The Preset rows of a plugin with Options::presets, in PresetRows.cpp,
	// each nothing or false for any other id or a plugin without presets:
	// whether a_id is 1 of the 3 hidden switches, changes:Presets,
	// own:Presets and about:Presets, and what each says, the words of a
	// row's line as html, the pick's place in the list for iPreset:Presets
	// and its change, which answers the page and is true for that id, the 2
	// text fields' words and a text typed into them, the list's entries,
	// the grey line under Preset written on its row each frame, true when it
	// changed it, and the 2 buttons' functions put on a_plugin, as AddButtons
	// does.
	[[nodiscard]] bool                                    IsPresetSwitch(std::string_view a_id);
	[[nodiscard]] std::optional<bool>                     PresetShows(std::string_view a_id);
	[[nodiscard]] std::optional<std::string>              PresetText(std::string_view a_id);
	[[nodiscard]] std::optional<std::int32_t>             PresetValue(std::string_view a_id);
	bool                                                  SetPreset(const Params& a_params, std::string_view a_id);
	[[nodiscard]] std::optional<std::string>              PresetString(std::string_view a_id);
	[[nodiscard]] std::optional<bool>                     SetPresetString(std::string_view a_id, std::string_view a_typed);
	[[nodiscard]] std::optional<std::vector<std::string>> PresetList(std::string_view a_id);
	bool                                                  PresetPageWork(Scaleform::GFx::Value& a_entries);
	void                                                  AddPresetButtons(Scaleform::GFx::Movie& a_movie, Scaleform::GFx::Value& a_plugin);

	// A value the page sent or got back, for a log line: true or false, a
	// text in quotes, a number, a list in brackets, else nothing. With
	// a_short a number is printed as {:g}, and any other value as a number.
	// In Mcm.cpp.
	[[nodiscard]] std::string Shown(const Scaleform::GFx::Value& a_value, bool a_short = false);

	// While the plugin's settings are locked, answers a change from the page
	// with false, says so in 1 debug line by the ini key a_key, or the id of a
	// number or text field of the plugin's own, and has the page drawn again,
	// so the row shows the value that stands, in Lock.cpp. True when it
	// refused. The Set answers ask it before the plugin's hooks, and never for
	// Log detail, Log files kept or bTraceLogs.
	[[nodiscard]] bool Refused(const Params& a_params, std::string_view a_key);

	// Greys the plugin's pages but its main page while its settings are
	// locked, and shuts them to the mouse and to Left, Right and Enter. On
	// the main page it moves a selection the lock hid to a drawn row, in
	// Lock.cpp. Called every frame of the main or pause menu.
	void ShutLocked(Scaleform::GFx::Movie& a_movie);
}
