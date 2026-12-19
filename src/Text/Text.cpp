#include "hxef/Text.h"

#include "hxef/Feature.h"
#include "hxef/ListFiles.h"
#include "hxef/Log.h"
#include "hxef/Parts.h"
#include "hxef/Plugin.h"
#include "hxef/Runtime.h"
#include "Text/Lines.h"

#include <cstddef>
#include <format>
#include <optional>
#include <string>
#include <string_view>

// The lines of the MCM page by their id, the library's own lines of a main
// page among them, the .ini lists line of Options::listFolders too, the Lock
// settings button's lines, and the names of parts
// and settings the page and the main log use. Text.h says where the other
// functions are, and Translations.cpp picks the player's language.
namespace hxef::Text
{
	namespace
	{
		// The ids of the main page's lines the library answers itself, after
		// the plugin's rows and sections, so a plugin's own line of the same id
		// wins. LOG_LEVEL_ID and LOG_FILES_ID are also the ids of their helps,
		// with MENU_HELP.
		constexpr std::string_view VERSION_ID = "version"sv;
		constexpr std::string_view LOG_ID = "Log"sv;
		constexpr std::string_view LOG_LEVEL_ID = "sLogLevel"sv;
		constexpr std::string_view LOG_FILES_ID = "iLogFiles"sv;

		// A part's name, from the plugin's Parts. Nothing for NO_PART and
		// from TraceFrom on.
		std::optional<Key> NameOf(Part a_part)
		{
			const auto* row = RowOfPart(a_part);
			if (!row) {
				return std::nullopt;
			}
			return row->name;
		}
	}

	const char* PickFor(Key a_key, Out a_out)
	{
		return a_out == Out::kLog ? InEnglish(a_key) : Pick(a_key);
	}

	std::string MenuLine(std::string_view a_id)
	{
		const auto help = a_id.ends_with(MENU_HELP);
		const auto key = help ? a_id.substr(0, a_id.size() - MENU_HELP.size()) : a_id;
		for (const auto& row : MenuRows()) {
			if (row.setting->key != key) {
				continue;
			}
			if (help) {
				return Pick(row.help);
			}
			return row.name ? Pick(*row.name) : PartName(PartOf(*row.setting));
		}
		for (const auto& line : PageLines()) {
			if (line.id == a_id) {
				if (line.tally.empty()) {
					return std::string{ Pick(line.line) };
				}
				const auto tally = ListFiles::Last(line.tally);
				const auto skipped = line.tallySkipped && tally.Skipped() > 0;
				return ListFiles::Counted(skipped ? *line.tallySkipped : line.line, tally);
			}
		}
		// The .ini lists line of the marker @hxef lists, for a plugin that
		// names its folders.
		if (const auto folders = Given().listFolders; a_id == ListFiles::LINES_ID && !folders.empty()) {
			const auto tally = ListFiles::Last(folders);
			return ListFiles::Counted(tally.Skipped() > 0 ? LIST_FILES_SKIPPED_LINE : LIST_FILES_LINE, tally);
		}
		// The help names the main log and its folder, CSFT.log in F4SE\CSFT.
		if (key == LOG_LEVEL_ID) {
			return help ? Say(LOG_LEVEL_HELP, Log::MainName(), Name()) : std::string{ Pick(LOG_LEVEL_NAME) };
		}
		if (key == LOG_FILES_ID) {
			return std::string{ Pick(help ? LOG_FILES_HELP : LOG_FILES_NAME) };
		}
		if (help) {
			return {};
		}
		if (a_id == VERSION_ID) {
			return Say(VERSION_LINE, Name(), PluginVersion(), Runtime::GameVersion());
		}
		return a_id == LOG_ID ? std::string{ Pick(LOG_TITLE) } : std::string{};
	}

	// Every line takes the same 3 slots, the plugin's short name, the custom
	// ini's file name and the key, and each language uses those it needs.
	std::string MenuLock(LockLine a_line)
	{
		const auto* lock = Settings::LockSwitch();
		if (!lock) {
			return {};
		}
		const auto key = [a_line] {
			switch (a_line) {
			case LockLine::kName:
				return LOCK_NAME;
			case LockLine::kHelp:
				return LOCK_HELP;
			case LockLine::kBox:
				return LOCK_BOX;
			case LockLine::kButton:
				return LOCK_BUTTON;
			case LockLine::kLine:
				return LOCK_LINE;
			}
			return LOCK_NAME;
		}();
		const auto file = Settings::FileName(Settings::UserFile());
		return Say(key, Name(), file, lock->key);
	}

	std::string PartName(Part a_part)
	{
		const auto name = NameOf(a_part);
		return name ? Pick(*name) : std::string{};
	}

	std::string_view PartLogName(Part a_part)
	{
		const auto name = NameOf(a_part);
		return name ? std::string_view{ InEnglish(*name) } : std::string_view{};
	}

	std::string SettingLogName(const Settings::Named& a_setting)
	{
		for (const auto& row : MenuRows()) {
			if (row.setting == &a_setting) {
				return std::string{ row.name ? std::string_view{ InEnglish(*row.name) } : PartLogName(PartOf(a_setting)) };
			}
		}
		return std::string{ a_setting.key };
	}
}
