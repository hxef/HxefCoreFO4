#include "hxef/Settings.h"

#include "hxef/Ini.h"
#include "hxef/Patch/Patch.h"
#include "hxef/Plugin.h"
#include "hxef/Presets.h"
#include "hxef/Runtime.h"
#include "hxef/Text.h"

#include <REX/CONVERT.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <ios>
#include <iterator>
#include <mutex>
#include <optional>
#include <source_location>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <variant>
#include <vector>

// Reading the base ini and the custom ini, the lock of the MCM page, keeping a
// change from the MCM page in the custom ini, and the Settings line with the
// summary after it. How the line prints a value is here, the line itself and
// the lists of switches and numbers are the plugin's, see hxef/Settings.h.
namespace hxef::Settings
{
	namespace
	{
		// -------------------------------------------------------------------
		// The 2 files
		// -------------------------------------------------------------------

		// Both files are Options::baseIni and userIni, from Fallout 4's folder,
		// which the engine runs from.

		// Changes from the page arrive one after another, and each reads the
		// file the last one wrote. Keep and Drop share this one lock for every
		// file they write.
		std::mutex g_userFileLock;

		bool Exists(const std::filesystem::path& a_file)
		{
			std::error_code ec;
			return std::filesystem::exists(a_file, ec);
		}

		// The whole file, or false when any of it cannot be read or it
		// changes size while it is read.
		bool ReadWhole(const std::filesystem::path& a_file, std::string& a_text)
		{
			std::error_code ec;
			const auto      size = std::filesystem::file_size(a_file, ec);
			if (ec) {
				return false;
			}
			std::ifstream file{ a_file, std::ios::binary };
			a_text.resize(size);
			return file && file.read(a_text.data(), static_cast<std::streamsize>(size)) &&
			       file.gcount() == static_cast<std::streamsize>(size) && file.peek() == std::ifstream::traits_type::eof();
		}

		bool WriteWhole(const std::filesystem::path& a_file, std::string_view a_text)
		{
			std::ofstream file{ a_file, std::ios::binary | std::ios::trunc };
			file.write(a_text.data(), static_cast<std::streamsize>(a_text.size()));
			file.close();
			return !file.fail();
		}

		// a_path in UTF-8, as every log line is written, or ? when it cannot
		// be converted.
		std::string Utf8Of(const std::filesystem::path& a_path)
		{
			std::string text;
			if (!REX::UTF16_TO_UTF8(a_path.native(), text)) {
				return "?";
			}
			return text;
		}

		// A file as Keep and Drop name it, the plugin's name for it first. With
		// presets, a preset's file goes by its folder from the base ini's,
		// MCM_Presets/Custom/My_Run.ini, and the 2 ini files keep their names.
		std::string LogName(const std::filesystem::path& a_file)
		{
			if (auto name = PluginFileName(a_file)) {
				return std::move(*name);
			}
			return Given().presets ? Presets::LogName(a_file) : FileName(a_file);
		}

		// At info, or at the log's own level when that is higher, so no level
		// hides the line.
		void Say(const std::string& a_line, std::source_location a_where = std::source_location::current())
		{
			REX::Impl::Log(a_where, std::max(LogLevelNow(), REX::ELogLevel::Info), a_line);
		}

		// What an edit of a file came to.
		enum class Edited
		{
			kFailed,
			kSame,  // the edit left the text as it was, so nothing is written
			kWritten,
		};

		// Edits a_file through a_edit, which is handed the whole text and
		// gives it back changed, or nothing when the game would not read the
		// edit. A file that is not there starts as a_first. a_what names the
		// change in a warning, such as "the change to iSaveWait".
		template <class Edit>
		Edited Rewrite(const std::filesystem::path& a_file, std::string_view a_first, std::string_view a_what, Edit a_edit)
		{
			const std::scoped_lock l{ g_userFileLock };
			const auto             name = LogName(a_file);

			// A file that cannot be read whole is never written over, or the
			// player's other keys would be lost.
			std::error_code ec;
			const auto      exists = std::filesystem::exists(a_file, ec);
			std::string     text;
			if (ec || (exists && !ReadWhole(a_file, text))) {
				REX::WARN("{:s} could not be read, so {:s} is not saved in it.", name, a_what);
				return Edited::kFailed;
			}

			// With no file nothing is on disk, so a_first alone is new text.
			const std::string before = text;
			if (!exists) {
				text = a_first;
			}
			const std::optional<std::string> edited = a_edit(std::string_view{ text });
			if (!edited) {
				REX::WARN("{:s} is not plain text or has a line that is only [, so {:s} is not saved in it.", name, a_what);
				return Edited::kFailed;
			}
			if (*edited == before) {
				return Edited::kSame;
			}

			// Written beside the file first and renamed over it, so a write
			// cut short never leaves the player's file half written. A new
			// file's folder is made first, in case none ships. A folder that
			// is there stays as it is.
			auto fresh = a_file;
			fresh += L".new";
			if (!exists) {
				std::filesystem::create_directories(a_file.parent_path(), ec);
			}
			if (!WriteWhole(fresh, *edited)) {
				REX::WARN("{:s} could not be written, so {:s} is not saved in {:s}.", LogName(fresh), a_what, name);
				std::filesystem::remove(fresh, ec);
				return Edited::kFailed;
			}
			std::filesystem::rename(fresh, a_file, ec);
			if (ec) {
				REX::WARN("{:s} could not be replaced, so {:s} is not saved in it: {:s}", name, a_what, ec.message());
				std::filesystem::remove(fresh, ec);
				return Edited::kFailed;
			}
			return Edited::kWritten;
		}

		// Set once as both files are read, and by Lock. Never cleared.
		std::atomic<bool> g_locked{ false };
	}

	// -------------------------------------------------------------------
	// Reading, changing and reporting
	// -------------------------------------------------------------------

	void Load()
	{
		// The base file first and the custom file over it, read into one
		// table, so the second pass sees every key and sets each value once.
		// With no custom file the base file is read twice for that pass.
		auto* store = REX::FIniSettingStore::GetSingleton();
		store->Init(Given().baseIni, Exists(UserFile()) ? Given().userIni : Given().baseIni);
		store->Load();

		// The lock is read here once, so only the next game start sees an
		// edit of either file.
		const auto* lock = LockSwitch();
		g_locked.store(lock && lock->GetValue());

		// The picked preset over both files, before the plugin's own reading
		// sees the values.
		if (Given().presets) {
			Presets::Load();
		}
		OnSettingsRead();
	}

	bool Locked()
	{
		return g_locked.load();
	}

	// The lock switch itself is the caller's to set and keep.
	void Lock()
	{
		g_locked.store(true);
	}

	void LogChange(std::string_view a_key, std::string_view a_old, std::string_view a_new, std::string_view a_from)
	{
		Say(std::format("{:s}: {:s} to {:s}, {:s}.", a_key, a_old, a_new, a_from));
	}

	const std::filesystem::path& UserFile()
	{
		static const std::filesystem::path file{ Given().userIni };
		return file;
	}

	const std::filesystem::path& BaseFile()
	{
		static const std::filesystem::path file{ Given().baseIni };
		return file;
	}

	std::string FileName(const std::filesystem::path& a_file)
	{
		return Utf8Of(a_file.filename());
	}

	bool Keep(std::string_view a_section, std::string_view a_key, std::string_view a_text, const std::filesystem::path& a_file,
		std::string_view a_first)
	{
		return Rewrite(a_file, a_first, std::format("the change to {:s}", a_key), [&](std::string_view a_old) {
			return IniText::WithKey(a_old, a_section, a_key, a_text);
		}) != Edited::kFailed;
	}

	bool Drop(std::string_view a_section, std::string_view a_key, const std::filesystem::path& a_file, std::string_view a_first,
		std::string_view a_stands)
	{
		const auto edited = Rewrite(a_file, a_first, std::format("the change to {:s}", a_key), [&](std::string_view a_old) {
			return IniText::WithoutKey(a_old, a_section, a_key);
		});
		// The plugin's own lines say what a drop in Options::quietDrops did,
		// and the presets' own lines what a pick or a description did to
		// [Presets].
		const auto quiet = (!Given().quietDrops.empty() && a_section == Given().quietDrops) ||
		                   (Given().presets && a_section == PRESET_KEY.section);
		if (edited == Edited::kWritten && !quiet) {
			const auto stands = a_stands.empty() ? std::format("{:s}'s", FileName(BaseFile())) : std::string{ a_stands };
			Say(std::format("{:s} no longer sets {:s}, so {:s} value stands.", LogName(a_file), a_key, stands));
		}
		return edited != Edited::kFailed;
	}

	std::optional<std::size_t> DropAll(const std::filesystem::path& a_file, std::span<const Named* const> a_keys)
	{
		std::size_t dropped = 0;
		const auto  edited = Rewrite(a_file, {}, "the reset", [&](std::string_view a_old) -> std::optional<std::string> {
			std::string text{ a_old };
			for (const auto* setting : a_keys) {
				auto without = IniText::WithoutKey(text, setting->section, setting->key);
				if (!without) {
					return std::nullopt;
				}
				if (*without != text) {
					++dropped;
					text = std::move(*without);
				}
			}
			return text;
		});
		if (edited == Edited::kFailed) {
			return std::nullopt;
		}
		return dropped;
	}

	bool ReadKept(const std::filesystem::path& a_file, std::string& a_text)
	{
		const std::scoped_lock l{ g_userFileLock };
		a_text.clear();
		std::error_code ec;
		const auto      exists = std::filesystem::exists(a_file, ec);
		return !ec && (!exists || ReadWhole(a_file, a_text));
	}

	void Report()
	{
		const auto base = Exists(BaseFile());
		const auto user = Exists(UserFile());
		const auto baseName = FileName(BaseFile());
		const auto userName = FileName(UserFile());
		auto       folder = BaseFile().parent_path();
		folder.make_preferred();

		// Where the reader stops early, see hxef/Ini.h.
		std::string text;
		const auto  stopped = user && ReadWhole(UserFile(), text) && text.find('\0') != std::string::npos;
		REX::INFO("{:s}{:s}",
			base ? std::format("{:s} read", baseName) : std::format("No {:s} in {:s}, so the defaults stand", baseName, Utf8Of(folder)),
			!user ? std::format(", and there is no {:s}.", userName) : stopped ? std::format(", and {:s} on top of it up to its first NUL byte.", userName) : std::format(", and {:s} on top of it.", userName));
		if (stopped) {
			REX::WARN("{:s} holds a NUL byte, as a file saved as UTF-16 does, and nothing after that byte counts. Save it as UTF-8.", userName);
		}
		if (Given().presets) {
			Presets::Report();
		}
		OnSettingsReport();

		const auto level = sLogLevel.GetValue();
		if (!IsLogLevel(level)) {
			REX::WARN("sLogLevel \"{:s}\" is not a level, so the log is at info.", level);
		}
		if (Locked()) {
			// bTraceLogs stays free with the other 2, by the name of its row.
			const auto traceLogs = std::ranges::contains(EverySwitch(), &bTraceLogs) ? std::format(", {:s}", Text::SettingLogName(bTraceLogs)) : std::string{};
			REX::INFO("{:s}'s settings are locked, so the MCM page changes none of them but Log detail{:s} and Log files kept. To unlock, set {:s}=0 in {:s} and restart the game.",
				Name(), traceLogs, LockSwitch()->key, userName);
		}
		ReportLine();
	}

	// -------------------------------------------------------------------
	// How the Settings line shows a setting
	// -------------------------------------------------------------------

	namespace
	{
		// Who has a setting's part, short for the Settings line: the DLLs,
		// another mod, or the game version, one the plugin does not support or
		// one with no place for it.
		std::string Owned(std::span<const Patch::Owner> a_owners)
		{
			std::string text;
			for (const auto& name : Patch::OwnerNames(a_owners, "another mod")) {
				text += text.empty() ? name : ", " + name;
			}
			if (!text.empty()) {
				return text;
			}
			return Runtime::Supported() ? std::format("no place on game version {:s}", Runtime::GameVersion()) :
			                              std::format("game version {:s} not supported", Runtime::GameVersion());
		}

		// An idle setting gets no mark, see Patch::Effect.
		std::string_view Mark(const Named& a_setting)
		{
			const auto effect = Patch::EffectOf(a_setting);
			return effect.idle ? ""sv : effect.None() ? "(no effect)"sv : !effect.off.empty() ? "(some)"sv : ""sv;
		}

		// Who has a switch or a stepper left to another mod, as Owned says it,
		// or nothing while it is free.
		std::optional<std::string> LeftTo(const Named& a_setting)
		{
			const auto yield = Patch::YieldOf(a_setting);
			if (!yield) {
				return std::nullopt;
			}
			std::vector<Patch::Owner> owners;
			for (const auto& cause : yield->causes) {
				for (const auto& owner : cause.owners) {
					if (std::ranges::find(owners, owner) == owners.end()) {
						owners.push_back(owner);
					}
				}
			}
			std::ranges::sort(owners, Patch::Before);
			return Owned(owners);
		}
	}

	std::string Shown(const Live<bool>& a_switch)
	{
		if (const auto owners = LeftTo(a_switch)) {
			return std::format("false({:s})", *owners);
		}
		return a_switch.GetValue() ? std::format("true{:s}", Mark(a_switch)) : "false";
	}

	std::string Shown(const Live<float>& a_number)
	{
		return std::format("{:g}{:s}", a_number.GetValue(), Mark(a_number));
	}

	std::string Shown(const Live<std::int32_t>& a_number)
	{
		if (const auto owners = LeftTo(a_number)) {
			return std::format("{:d}({:s})", a_number.GetValue(), *owners);
		}
		return std::format("{:d}{:s}", a_number.GetValue(), Mark(a_number));
	}

	// -------------------------------------------------------------------
	// The Settings line
	// -------------------------------------------------------------------

	std::string LineFrom(std::span<const Setting> a_rows, std::string_view a_tail)
	{
		std::string      line = "Settings:";
		std::string_view section;
		const auto       say = [&](const Named& a_setting, const std::string& a_value) {
			if (a_setting.section != section) {
				section = a_setting.section;
				std::format_to(std::back_inserter(line), " [{:s}]", section);
			}
			std::format_to(std::back_inserter(line), " {:s}={:s}", a_setting.key, a_value);
		};
		for (const auto& row : a_rows) {
			std::visit([&](const auto* a_live) {
				if (a_live->section != iLogFiles.section) {
					say(*a_live, Shown(*a_live));
				}
			}, row);
		}
		if (const auto* lock = LockSwitch()) {
			say(*lock, Word(Locked()));
		}
		std::format_to(std::back_inserter(line), " [Log] sLogLevel={:s}", LogLevelWord());
		if (std::ranges::contains(EverySwitch(), &bTraceLogs)) {
			std::format_to(std::back_inserter(line), " bTraceLogs={:s}", Word(bTraceLogs.GetValue()));
		}
		std::format_to(std::back_inserter(line), " iLogFiles={:d}", iLogFiles.GetValue());
		if (Given().presets) {
			std::format_to(std::back_inserter(line), " [{:s}] {:s}={:s}", PRESET_KEY.section, PRESET_KEY.key, Presets::PickedStem());
		}
		line += a_tail;
		return line;
	}

	void ReportLine(bool a_always)
	{
		REX::INFO("{:s}", SettingsLine());
		// Above info the main log drops these lines, so no summary is kept and
		// the next one at info is written in full.
		if (LogLevelNow() > REX::ELogLevel::Info) {
			Patch::KeepSummary({});
			return;
		}
		// Every summary written is kept, so the next one compares with it.
		const auto summary = Patch::Summary();
		if (Patch::KeepSummary(summary) || a_always) {
			for (const auto& text : summary) {
				REX::INFO("{:s}", text);
			}
		}
	}

	// -------------------------------------------------------------------
	// Numbers held to their MCM row's ends
	// -------------------------------------------------------------------

	namespace
	{
		// Holds a_number as Held reads it. True when that changed it. A
		// float's -0 becomes 0 with no line of its own, so the Settings line
		// and the MCM row read the 0 that Held gives.
		template <class T>
		bool Hold(Live<T>& a_number)
		{
			const auto typed = a_number.GetValue();
			const auto read = a_number.Held();
			if (read == typed) {
				if constexpr (std::is_floating_point_v<T>) {
					if (std::signbit(read) != std::signbit(typed)) {
						a_number.SetValue(read);
					}
				}
				return false;
			}
			if constexpr (std::is_floating_point_v<T>) {
				if (std::isnan(read) && std::isnan(typed)) {
					return false;
				}
			}
			a_number.SetValue(read);
			LogChange(a_number.key, Word(typed), Word(read), "since its MCM row has no such value");
			return true;
		}
	}

	std::size_t HoldInRange(const Named* a_only)
	{
		std::size_t held = 0;
		bool        logFiles = false;
		for (const auto& number : Numbers()) {
			std::visit([&](auto* a_live) {
				logFiles = logFiles || static_cast<const Named*>(a_live) == &iLogFiles;
				if ((!a_only || a_only == a_live) && Hold(*a_live)) {
					++held;
				}
			}, number);
		}
		// A plugin's Numbers may leave the library's own number out.
		if (!logFiles && (!a_only || a_only == &iLogFiles) && Hold(iLogFiles)) {
			++held;
		}
		return held;
	}
}
