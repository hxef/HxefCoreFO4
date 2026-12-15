#include "Mcm/Bridge.h"

#include "Mcm/Notes.h"
#include "hxef/Flash.h"
#include "hxef/Mcm.h"
#include "hxef/Patch/Patch.h"
#include "hxef/Settings.h"
#include "hxef/Text.h"
#include "hxef/Trace.h"

#include <Scaleform/G/GFx_ASMovieRootBase.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <format>
#include <limits>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>

// MCM.swf asks root.mcm for a value as
// GetModSettingBool("CSFT", "iSaves:Saving"), changes it with the new value as
// a third argument, and asks for a line of text as GetFullName("CSFT|iSaves").
// These answer the calls Mcm.cpp finds are the plugin's, from the plugin's own
// answers first, see PluginShows, PluginText and PluginValue, then from the
// lock, Settings, Text and, through Notes.cpp, what Patch left to other mods.
// A plugin with text fields or lists answers them through PluginString,
// PluginSetString and PluginList, and the Preset rows of a plugin with
// presets are answered from PresetRows.cpp before the plugin's hooks.
namespace hxef::Mcm
{
	namespace
	{
		// The log level is a number on the page, its place in the stepper from
		// 0 for trace, and a word in the ini.
		constexpr std::string_view LOG_LEVEL_ID = "iLogLevel:Log"sv;
		constexpr std::string_view LOG_SECTION = "Log"sv;
		constexpr std::string_view LOG_KEY = "sLogLevel"sv;

		// Log files kept, a whole number of the library's own, see
		// Settings::iLogFiles.
		constexpr std::string_view LOG_FILES_ID = "iLogFiles:Log"sv;

		// a_number as a whole number, or nothing for one out of range. Also
		// nothing for NaN.
		std::optional<std::int32_t> WholeOf(double a_number)
		{
			if (!(a_number >= static_cast<double>(std::numeric_limits<std::int32_t>::min()) &&
					a_number <= static_cast<double>(std::numeric_limits<std::int32_t>::max()))) {
				return std::nullopt;
			}
			return static_cast<std::int32_t>(std::lround(a_number));
		}

		// The whole number a change from the page sends, as WholeOf.
		std::optional<std::int32_t> WholeSent(const Params& a_params)
		{
			return WholeOf(Flash::AsNumber(a_params.args[2]));
		}

		// A change of a number of the plugin's own with no setting behind it,
		// one PluginValue answers, such as a list's pick, handed to PluginSet
		// whole. While locked it is refused before the plugin sees it. False
		// for any other id.
		bool SetOwn(const Params& a_params, std::string_view a_id)
		{
			if (!PluginValue(a_id)) {
				return false;
			}
			if (Refused(a_params, a_id)) {
				return true;
			}
			auto sent = a_params.argCount > 2 ? Flash::AsNumber(a_params.args[2]) : std::numeric_limits<double>::quiet_NaN();
			Answer(a_params, PluginSet(a_id, sent).value_or(false));
			return true;
		}

		// Log files kept only changes its value and owes it to the custom ini,
		// since it acts at the next game start, see hxef/Log.h.
		void SetLogFiles(const Params& a_params)
		{
			const auto value = a_params.argCount < 3 ? std::nullopt : WholeSent(a_params);
			if (!value) {
				Answer(a_params, false);
				return;
			}
			auto&      files = Settings::iLogFiles;
			const auto before = files.GetValue();
			files.SetValue(*value);
			Owe(files.section, files.key, Settings::Word(before), Settings::Word(*value), Settings::Word(files.GetValueDefault()));
			Answer(a_params, true);
		}
	}

	// Said once for each id, since the page asks again every time it is
	// drawn. An unknown id means config.json and the DLL are from different
	// versions.
	void Unknown(std::string_view a_id)
	{
		static std::mutex                      lock;
		static std::unordered_set<std::string> said;
		const std::scoped_lock                 l{ lock };
		if (said.emplace(a_id).second) {
			REX::WARN("The MCM page asks for {:s}, which {:s} does not know.", a_id, Name());
		}
	}

	// A plain Value keeps only a pointer to the text, so the movie is handed
	// a copy of its own.
	void AnswerText(const Params& a_params, const std::string& a_text)
	{
		if (a_params.retVal && a_params.movie && a_params.movie->asMovieRoot) {
			a_params.movie->asMovieRoot->CreateString(a_params.retVal, a_text.c_str());
		}
	}

	// -------------------------------------------------------------------
	// The answers
	// -------------------------------------------------------------------

	void GetBool(const Params& a_params, std::string_view a_id)
	{
		if (const auto* hide = HideOf(a_id); (hide && hide->keepsPage) || IsPresetSwitch(a_id)) {
			KeepOpenPage(a_params.movie, a_id);
		}
		if (const auto shows = PresetShows(a_id)) {
			Answer(a_params, *shows);
			return;
		}
		if (const auto shows = PluginShows(a_id)) {
			Answer(a_params, *shows);
			return;
		}
		if (const auto shows = LockShows(a_id)) {
			Answer(a_params, *shows);
			return;
		}
		if (const auto shows = Shows(a_id)) {
			Answer(a_params, *shows);
			return;
		}
		if (const auto shows = ListsShows(a_id)) {
			Answer(a_params, *shows);
			return;
		}
		const auto* on = Settings::SwitchById(a_id);
		if (!on) {
			Unknown(a_id);
		}
		Answer(a_params, on && on->GetValue());
	}

	void GetInt(const Params& a_params, std::string_view a_id)
	{
		if (const auto picked = PresetValue(a_id)) {
			Answer(a_params, *picked);
			return;
		}
		if (const auto own = PluginValue(a_id)) {
			Answer(a_params, WholeOf(*own).value_or(0));
			return;
		}
		if (const auto* whole = Settings::NumberById<std::int32_t>(a_id)) {
			Answer(a_params, whole->GetValue());
			return;
		}
		if (a_id == LOG_FILES_ID) {
			Answer(a_params, Settings::iLogFiles.GetValue());
			return;
		}
		if (a_id != LOG_LEVEL_ID) {
			Unknown(a_id);
			Answer(a_params, std::int32_t{ 0 });
			return;
		}
		Answer(a_params, static_cast<std::int32_t>(Settings::LogLevelIndex()));
	}

	void GetFloat(const Params& a_params, std::string_view a_id)
	{
		if (const auto own = PluginValue(a_id)) {
			Answer(a_params, *own);
			return;
		}
		const auto* number = Settings::NumberById<float>(a_id);
		if (!number) {
			Unknown(a_id);
		}
		Answer(a_params, number ? static_cast<double>(number->GetValue()) : 0.0);
	}

	// A switch left to another mod stays off while the game runs, see
	// Patch.h, so the page cannot turn it on. While the settings are locked
	// no change is taken, see Refused, but of bTraceLogs, which a plugin lists
	// in EverySwitch for its Bug report logs row: it changes no rule and a bug
	// report needs it, as Log detail and Log files kept.
	void SetBool(const Params& a_params, std::string_view a_id)
	{
		auto* on = Settings::SwitchById(a_id);
		if (!on) {
			Unknown(a_id);
		}
		if (!on || a_params.argCount < 3) {
			Answer(a_params, false);
			return;
		}
		if (on != &Settings::bTraceLogs && Refused(a_params, on->key)) {
			return;
		}
		if (Patch::IsYielded(*on)) {
			REX::INFO("{:s} stays false. {:s}", on->key, Patch::OffLine(*on));
			Answer(a_params, false);
			return;
		}

		const auto& arg = a_params.args[2];
		const auto  value = arg.IsBoolean() ? arg.GetBoolean() : Flash::AsNumber(arg) != 0.0;
		const auto  before = on->GetValue();
		on->SetValue(value);
		if (on == &Settings::bTraceLogs) {
			Trace::Switch(value);
		}
		Owe(on->section, on->key, Settings::Word(before), Settings::Word(value), Settings::Word(on->GetValueDefault()));
		if (value != before) {
			HoldAndFollow(*on);
		}
		Answer(a_params, true);
	}

	// A stepper left to another mod stays at 0, its off value, as a switch
	// stays off, see SetBool. Log detail and Log files kept stay free while
	// the settings are locked, since they change no rule and a bug report
	// needs them, and never reach the plugin's hooks.
	void SetInt(const Params& a_params, std::string_view a_id)
	{
		if (SetPreset(a_params, a_id)) {
			return;
		}
		auto* whole = Settings::NumberById<std::int32_t>(a_id);
		if (a_id == LOG_FILES_ID) {
			SetLogFiles(a_params);
			return;
		}
		if (!whole && a_id != LOG_LEVEL_ID && SetOwn(a_params, a_id)) {
			return;
		}
		if (!whole && a_id != LOG_LEVEL_ID) {
			Unknown(a_id);
		}
		if ((!whole && a_id != LOG_LEVEL_ID) || a_params.argCount < 3) {
			Answer(a_params, false);
			return;
		}
		if (a_id != LOG_LEVEL_ID && whole && Refused(a_params, whole->key)) {
			return;
		}
		if (whole && Patch::IsYielded(*whole)) {
			REX::INFO("{:s} stays 0. {:s}", whole->key, Patch::OffLine(*whole));
			Answer(a_params, false);
			return;
		}
		if (whole) {
			auto number = Flash::AsNumber(a_params.args[2]);
			if (const auto taken = PluginSet(a_id, number)) {
				Answer(a_params, *taken);
				return;
			}
			const auto sent = WholeOf(number);
			if (!sent) {
				Answer(a_params, false);
				return;
			}
			const auto value = *sent;
			const auto before = whole->GetValue();
			whole->SetValue(value);
			Owe(whole->section, whole->key, Settings::Word(before), Settings::Word(value), Settings::Word(whole->GetValueDefault()));
			if (value != before) {
				HoldAndFollow(*whole);
			}
			Answer(a_params, true);
			return;
		}
		// Also false for NaN.
		const auto place = Flash::AsNumber(a_params.args[2]);
		if (!(place >= 0.0 && place <= static_cast<double>(std::numeric_limits<std::uint32_t>::max()))) {
			Answer(a_params, false);
			return;
		}

		const std::string before{ Settings::LogLevelWord() };
		Settings::SetLogLevel(static_cast<std::uint32_t>(place));
		Owe(LOG_SECTION, LOG_KEY, before, Settings::LogLevelWord(), Settings::LogLevelDefaultWord());
		Answer(a_params, true);
	}

	void SetFloat(const Params& a_params, std::string_view a_id)
	{
		auto* number = Settings::NumberById<float>(a_id);
		if (!number && SetOwn(a_params, a_id)) {
			return;
		}
		if (!number) {
			Unknown(a_id);
		}
		if (!number || a_params.argCount < 3) {
			Answer(a_params, false);
			return;
		}
		if (Refused(a_params, number->key)) {
			return;
		}
		auto value = static_cast<float>(Flash::AsNumber(a_params.args[2]));
		if (!std::isfinite(value)) {
			Answer(a_params, false);
			return;
		}
		// The plugin may take the change or move the value first, as a slider
		// shown from another point than its setting's.
		double sent = value;
		if (const auto taken = PluginSet(a_id, sent)) {
			Answer(a_params, *taken);
			return;
		}
		value = static_cast<float>(sent);
		// A slider dragged back to 0 can give -0, which prints as -0 and would
		// never match the base ini's 0.
		if (value == 0.0F) {
			value = 0.0F;
		}

		const auto before = number->GetValue();
		number->SetValue(value);
		Owe(number->section, number->key, Settings::Word(before), Settings::Word(value), Settings::Word(number->GetValueDefault()));
		if (value != before) {
			HoldAndFollow(*number);
		}
		Answer(a_params, true);
	}

	// An empty answer leaves MCM's own text, which is the id itself. MCM
	// draws every line as htmlText, names and section titles too, so each is
	// escaped. A grey row, a button and the plugin's own words come as html
	// already, see PluginText. A line of Text::PageLines that asks for grey
	// is drawn as the grey rows are, and so is the list files line of
	// Options::listFolders.
	void GetFullName(const Params& a_params, std::string_view a_id)
	{
		std::string text;
		if (auto note = Note(a_id)) {
			text = std::move(*note);
		} else if (auto button = ButtonText(a_id)) {
			text = std::move(*button);
		} else if (auto preset = PresetText(a_id)) {
			text = std::move(*preset);
		} else if (auto own = PluginText(a_id)) {
			text = std::move(*own);
		} else if (auto lock = LockText(a_id)) {
			text = std::move(*lock);
		} else {
			const auto grey = std::ranges::any_of(Text::PageLines(), [a_id](const Text::PageLine& a_line) { return a_line.grey && a_line.id == a_id; }) || ListsGrey(a_id);
			const auto line = Flash::HtmlEscaped(Text::MenuLine(a_id));
			text = grey ? Grey(line) : line;
			if (text.empty()) {
				Unknown(std::format("{:s}|{:s}", Name(), a_id));
			}
		}
		AnswerText(a_params, text);
	}

	// -------------------------------------------------------------------
	// Text fields and lists, see Options::mcmTexts
	// -------------------------------------------------------------------

	// MCM sends a typed text only when it differs from the one the field
	// opened with.
	void GetString(const Params& a_params, std::string_view a_id)
	{
		auto text = PresetString(a_id);
		text = text ? text : PluginString(a_id);
		if (!text) {
			Unknown(a_id);
		}
		AnswerText(a_params, text.value_or(std::string{}));
	}

	// MCM sends the text typed once Enter is pressed. While locked it is
	// refused before the plugin sees it, see Refused.
	void SetString(const Params& a_params, std::string_view a_id)
	{
		const auto preset = PresetString(a_id).has_value();
		const auto known = preset || PluginString(a_id).has_value();
		if (!known) {
			Unknown(a_id);
		}
		if (!known || a_params.argCount < 3 || !a_params.args[2].IsString() || !a_params.args[2].GetString()) {
			Answer(a_params, false);
			return;
		}
		if (Refused(a_params, a_id)) {
			return;
		}
		const auto* typed = a_params.args[2].GetString();
		Answer(a_params, (preset ? SetPresetString(a_id, typed) : PluginSetString(a_id, typed)).value_or(false));
	}

	// MCM draws each entry as plain text and shrinks a long one to fit its
	// field.
	void GetList(const Params& a_params, std::string_view a_id)
	{
		if (!a_params.retVal || !a_params.movie || !a_params.movie->asMovieRoot) {
			return;
		}
		a_params.movie->CreateArray(a_params.retVal);
		auto entries = PresetList(a_id);
		entries = entries ? entries : PluginList(a_id);
		if (!entries) {
			Unknown(std::format("{:s}|{:s}", Name(), a_id));
			return;
		}
		for (const auto& entry : *entries) {
			Scaleform::GFx::Value text;
			a_params.movie->asMovieRoot->CreateString(&text, entry.c_str());
			a_params.retVal->PushBack(text);
		}
	}
}
