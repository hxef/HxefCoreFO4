#include "Mcm/Bridge.h"

#include "Mcm/Notes.h"
#include "hxef/Box.h"
#include "hxef/Flash.h"
#include "hxef/Log.h"
#include "hxef/Mcm.h"
#include "hxef/PresetKeys.h"
#include "hxef/Presets.h"
#include "hxef/Settings.h"
#include "hxef/Text.h"
#include "hxef/Trace.h"

#include <Scaleform/G/GFx_ASMovieRootBase.h>

#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <limits>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// What MCM asks of the Preset rows on the main page of a plugin with
// Options::presets: the Preset list and its pick, the grey line under it, the
// Save as new preset and Describe preset text fields, the Reset preset and
// Delete preset buttons, the 3 hidden switches that show them, and the words
// of each row. MCM asks for the list as GetListFromForm("<name>|presets") and
// for the pick's place in it at every build and refresh of the page, the place
// first. Each action writes what the page still owes first, so a setting made
// a moment before lands in the file it was made for. The rows' ids are those
// of the block texts.join_config writes, see xmake/texts.lua.
namespace hxef::Mcm
{
	namespace
	{
		using Scaleform::GFx::Value;

		// The ids config.json gives the rows, and the list's id.
		constexpr std::string_view PRESET_ID = "iPreset:Presets"sv;
		constexpr std::string_view LIST_ID = "presets"sv;
		constexpr std::string_view SAVE_ID = "sSavePreset:Presets"sv;
		constexpr std::string_view DESCRIBE_ID = "sDescribePreset:Presets"sv;
		constexpr std::string_view CHANGES_ID = "changes:Presets"sv;
		constexpr std::string_view OWN_ID = "own:Presets"sv;
		constexpr std::string_view ABOUT_ID = "about:Presets"sv;
		constexpr std::string_view ABOUT_LINE = "preset.about"sv;

		// The lines of the rows' names and helps, by their ids without
		// <name>|, and the section's title.
		constexpr std::string_view TITLE_LINE = "Presets"sv;
		constexpr std::string_view PRESET_LINE = "iPreset"sv;
		constexpr std::string_view SAVE_LINE = "sSavePreset"sv;
		constexpr std::string_view DESCRIBE_LINE = "sDescribePreset"sv;
		constexpr std::string_view RESET_BUTTON = "ResetPreset"sv;
		constexpr std::string_view DELETE_BUTTON = "DeletePreset"sv;

		// The plugin's own lines, by their keys in its en.ini, see
		// hxef/Presets.h.
		constexpr std::string_view HELP_KEY = "PRESET_HELP"sv;
		constexpr std::string_view ABOUT_DEFAULT_KEY = "PRESET_ABOUT_DEFAULT"sv;

		// -------------------------------------------------------------------
		// The words
		// -------------------------------------------------------------------

		// Default in the player's language, the list's first entry.
		std::string DefaultWord()
		{
			return Text::Pick(Text::PRESET_DEFAULT);
		}

		// A line of the plugin's own by its key, or empty when its en.ini
		// has none.
		std::string PluginLine(std::string_view a_key)
		{
			const auto key = Text::KeyOf(a_key, Text::Table::kPlugin);
			return key ? std::string{ Text::Pick(*key) } : std::string{};
		}

		// The grey line under Preset. For Default, a_stem empty, the plugin's
		// PRESET_ABOUT_DEFAULT. A shipped file someone rewrote shows its own
		// words, so a shipped or downloaded preset's line is translated only
		// while its file holds the English of the plugin's PRESET_ABOUT_ line
		// of its file name without the prefix. Else a_text as written.
		std::string AboutText(std::string_view a_stem, bool a_original, std::string_view a_text)
		{
			if (a_stem.empty()) {
				return PluginLine(ABOUT_DEFAULT_KEY);
			}
			if (const auto key = a_original ? Text::KeyOf(std::format("PRESET_ABOUT_{:s}", a_stem), Text::Table::kPlugin) : std::nullopt;
				key && std::string_view{ Text::InEnglish(*key) } == a_text) {
				return Text::Pick(*key);
			}
			return std::string{ a_text };
		}

		// The last line under Preset and what it was built from, since the
		// page asks for it every frame.
		struct BuiltAbout
		{
			std::mutex       lock;
			bool             built = false;
			Presets::About   about;
			std::string      code;  // the player's language
			std::string      line;
		};
		BuiltAbout g_about;

		// MCM asks a text row's words once as it builds the page and never at
		// a refresh, so AboutRow writes the line on the row each time it
		// changes. It changes with a pick, a reset, a delete, a save or the
		// language.
		std::string AboutLine()
		{
			auto                   about = Presets::PickedAbout();
			const std::string_view code = Text::LayoutNow().code;
			const std::scoped_lock l{ g_about.lock };
			auto&                  last = g_about.about;
			if (g_about.built && last.stem == about.stem && last.kind == about.kind && last.text == about.text && g_about.code == code) {
				return g_about.line;
			}
			const auto text = Presets::AboutCut(AboutText(Presets::Unprefixed(about.stem), about.kind == Presets::Kind::kOriginal, about.text));
			g_about.line = text.empty() ? std::string{} : std::format("<font color=\"{:s}\">{:s}</font>", GREY, Flash::HtmlEscaped(text));
			g_about.about = std::move(about);
			g_about.code = code;
			g_about.built = true;
			return g_about.line;
		}

		// The row keeps these words while it hides.
		std::string AboutWords()
		{
			auto line = AboutLine();
			if (line.empty()) {
				line = " ";
			}
			return line;
		}

		// -------------------------------------------------------------------
		// The buttons
		// -------------------------------------------------------------------

		// The picked preset's name without (Custom), Default in the player's
		// language.
		std::string PickedShown()
		{
			return Presets::PickedStem().empty() ? DefaultWord() : Presets::PickedName();
		}

		// After RESET, while the preset the box asked about is still picked
		// and still has changes.
		bool Reset(const std::string& a_stem)
		{
			if (Presets::PickedStem() != a_stem || !Presets::PickedHasChanges()) {
				return false;
			}
			for (const auto* setting : Presets::Reset()) {
				Followed(*setting);
			}
			return true;
		}

		// After DELETE, while the own preset the box asked about is still
		// picked. A removal that failed changes nothing and says so in a box.
		bool Delete(const std::string& a_stem)
		{
			if (Presets::PickedStem() != a_stem || !Presets::PickedIsOwn()) {
				return false;
			}
			const auto name = Presets::PickedName();
			const auto changed = Presets::Delete();
			if (!changed) {
				Box::Tell(Text::Say(Text::PRESET_DELETE_FAILED, name, Log::MainName()));
				return false;
			}
			for (const auto* setting : *changed) {
				Followed(*setting);
			}
			return true;
		}

		// Which button called, as the function's userData.
		enum class PresetButton : std::uintptr_t
		{
			kReset,
			kDelete,
		};

		// Each asks first in the plugin's box, RESET or DELETE then CANCEL,
		// and the yes runs as an F4SE task, so a box it opens queues after
		// this one. While the settings are locked the press is refused, as
		// every button of the plugin's is.
		class Pressed final : public Scaleform::GFx::FunctionHandler
		{
		public:
			void Call(const Params& a_params) override
			{
				const auto button = static_cast<PresetButton>(reinterpret_cast<std::uintptr_t>(a_params.userData));
				const auto id = button == PresetButton::kReset ? RESET_BUTTON : DELETE_BUTTON;
				if (Settings::Locked()) {
					REX::DEBUG("MCM's {:s} button is refused, as {:s}'s settings are locked.", id, Name());
					RefreshSoon();
					return;
				}
				const auto stem = Presets::PickedStem();
				const auto name = PickedShown();
				if (button == PresetButton::kReset) {
					Box::Confirm({ .button = "Reset preset"sv, .about = name, .body = Text::Say(Text::PRESET_RESET_BODY, name),
									 .yes = Box::RESET_WORD, .owed = "reset"sv, .when = Box::Yes::kAsTask },
						[stem] { return Reset(stem); });
				} else {
					Box::Confirm({ .button = "Delete preset"sv, .about = name, .body = Text::Say(Text::PRESET_DELETE_BODY, name),
									 .yes = Box::DELETE_WORD, .owed = "delete"sv, .when = Box::Yes::kAsTask },
						[stem] { return Delete(stem); });
				}
			}
		};

		Pressed g_pressed;

		// Said once a session, since the movie loads at every pause.
		std::atomic<bool> g_warned{ false };

		// -------------------------------------------------------------------
		// Describe preset and Save as new preset
		// -------------------------------------------------------------------

		// The field shows only while an own preset is picked, and its
		// refreshMenu draws the page again, so the line under Preset follows
		// at once. A line that could not be written says so in a box.
		bool Describe(std::string_view a_typed)
		{
			WriteOwed("description");
			const auto end = Presets::Describe(a_typed);
			if (end == Presets::DescribeEnd::kNotWritten) {
				Box::Tell(Text::Say(Text::PRESET_DESCRIBE_FAILED, Presets::PickedName(), Log::MainName()));
			}
			return end == Presets::DescribeEnd::kKept || end == Presets::DescribeEnd::kRemoved;
		}

		// The new preset is picked with the settings in play, so no value
		// changes, and the row's refreshMenu draws the page again. A save
		// that failed says why in a box, and the row empties all the same.
		bool Save(std::string_view a_typed)
		{
			WriteOwed("save");
			const auto saved = Presets::Save(a_typed, DefaultWord());
			if (saved.end == Presets::SaveEnd::kNoName) {
				Box::Tell(Text::Pick(Text::PRESET_SAVE_NO_NAME));
			} else if (saved.end == Presets::SaveEnd::kNotWritten) {
				Box::Tell(Text::Say(Text::PRESET_SAVE_FAILED, saved.name, Log::MainName()));
			}
			return saved.end == Presets::SaveEnd::kSaved;
		}
	}

	// -------------------------------------------------------------------
	// The answers
	// -------------------------------------------------------------------

	bool IsPresetSwitch(std::string_view a_id)
	{
		return Given().presets && (a_id == CHANGES_ID || a_id == OWN_ID || a_id == ABOUT_ID);
	}

	// Reset preset shows while the picked preset has changes, Delete preset
	// and Describe preset while it is the player's own, the grey line while
	// it says something.
	std::optional<bool> PresetShows(std::string_view a_id)
	{
		if (!IsPresetSwitch(a_id)) {
			return std::nullopt;
		}
		if (a_id == CHANGES_ID) {
			return Presets::PickedHasChanges();
		}
		if (a_id == OWN_ID) {
			return Presets::PickedIsOwn();
		}
		return !AboutLine().empty();
	}

	// Each as html, as MCM draws every line.
	std::optional<std::string> PresetText(std::string_view a_id)
	{
		if (!Given().presets) {
			return std::nullopt;
		}
		if (a_id == ABOUT_LINE) {
			return AboutWords();
		}
		const auto help = a_id.ends_with(Text::MENU_HELP);
		const auto id = help ? a_id.substr(0, a_id.size() - Text::MENU_HELP.size()) : a_id;
		const auto pick = [help](Text::Key a_name, Text::Key a_help) { return std::string{ Text::Pick(help ? a_help : a_name) }; };
		std::string text;
		if (id == TITLE_LINE && !help) {
			text = Text::Pick(Text::PRESETS_TITLE);
		} else if (id == PRESET_LINE) {
			text = help ? PluginLine(HELP_KEY) : std::string{ Text::Pick(Text::PRESET_NAME) };
		} else if (id == RESET_BUTTON) {
			text = pick(Text::PRESET_RESET_NAME, Text::PRESET_RESET_HELP);
		} else if (id == DELETE_BUTTON) {
			text = pick(Text::PRESET_DELETE_NAME, Text::PRESET_DELETE_HELP);
		} else if (id == DESCRIBE_LINE) {
			text = pick(Text::PRESET_DESCRIBE_NAME, Text::PRESET_DESCRIBE_HELP);
		} else if (id == SAVE_LINE) {
			text = help ? Text::Say(Text::PRESET_SAVE_HELP, Presets::CustomFolder()) : std::string{ Text::Pick(Text::PRESET_SAVE_NAME) };
		} else {
			return std::nullopt;
		}
		return Flash::HtmlEscaped(text);
	}

	std::optional<std::int32_t> PresetValue(std::string_view a_id)
	{
		if (!Given().presets || a_id != PRESET_ID) {
			return std::nullopt;
		}
		return static_cast<std::int32_t>(Presets::Picked());
	}

	// MCM sends the place of the entry picked in the last list. The row's
	// refreshMenu draws the page again 0.05 s later.
	bool SetPreset(const Params& a_params, std::string_view a_id)
	{
		if (!Given().presets || a_id != PRESET_ID) {
			return false;
		}
		if (Refused(a_params, a_id)) {
			return true;
		}
		// Also false for NaN.
		const auto place = a_params.argCount > 2 ? Flash::AsNumber(a_params.args[2]) : -1.0;
		if (!(place >= 0.0 && place <= static_cast<double>(std::numeric_limits<std::uint32_t>::max()))) {
			Answer(a_params, false);
			return true;
		}
		WriteOwed("pick");
		for (const auto* setting : Presets::Pick(static_cast<std::size_t>(std::lround(place)))) {
			Followed(*setting);
		}
		Answer(a_params, true);
		return true;
	}

	// Both text fields answer empty, so after a save or a description each
	// reads empty again and the next text is sent, since MCM sends only a
	// text that differs from the one the field opened with.
	std::optional<std::string> PresetString(std::string_view a_id)
	{
		if (!Given().presets || (a_id != SAVE_ID && a_id != DESCRIBE_ID)) {
			return std::nullopt;
		}
		return std::string{};
	}

	// MCM sends the text typed once Enter is pressed, a line for Describe
	// preset or a name, once the lock let it through.
	std::optional<bool> SetPresetString(std::string_view a_id, std::string_view a_typed)
	{
		if (!PresetString(a_id)) {
			return std::nullopt;
		}
		return a_id == DESCRIBE_ID ? Describe(a_typed) : Save(a_typed);
	}

	// Default in the player's language, and Default or a shipped preset the
	// player changed with (Custom).
	std::optional<std::vector<std::string>> PresetList(std::string_view a_id)
	{
		if (!Given().presets || a_id != LIST_ID) {
			return std::nullopt;
		}
		std::vector<std::string> list;
		for (const auto& entry : Presets::Entries()) {
			const auto name = entry.kind == Presets::Kind::kDefault ? DefaultWord() : entry.name;
			list.push_back(entry.kind != Presets::Kind::kOwn && entry.changed > 0 ? Text::Say(Text::PRESET_CUSTOM, name) : name);
		}
		return list;
	}

	bool PresetPageWork(Value& a_entries)
	{
		if (!Given().presets) {
			return false;
		}
		const auto count = a_entries.GetArraySize();
		for (std::uint32_t i = 0; i < count; i++) {
			Value entry;
			Value id;
			if (!a_entries.GetElement(i, &entry) || !entry.IsObject() || !entry.GetMember("id"sv, &id) || !id.IsString() || !id.GetString() ||
				id.GetString() != ABOUT_LINE) {
				continue;
			}
			const auto line = AboutWords();
			if (Flash::String(entry, "text"sv) == line) {
				return false;
			}
			entry.SetMember("text"sv, Value(std::string_view{ line }));
			Trace::Line("menu", "MCM row {:s} now reads {:s}", ABOUT_LINE, line);
			return true;
		}
		return false;
	}

	void AddPresetButtons(Scaleform::GFx::Movie& a_movie, Value& a_plugin)
	{
		if (!Given().presets || !a_plugin.IsObject()) {
			return;
		}
		for (const auto& [id, button] : { std::pair{ RESET_BUTTON, PresetButton::kReset }, std::pair{ DELETE_BUTTON, PresetButton::kDelete } }) {
			Value function;
			a_movie.CreateFunction(&function, &g_pressed, reinterpret_cast<void*>(std::to_underlying(button)));
			if (!a_plugin.SetMember(id, function)) {
				Log::WarnOnce(g_warned, "MCM's {:s} button could not be given its function, so it does nothing.", id);
			}
		}
	}
}
