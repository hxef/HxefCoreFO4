#pragma once

#include "hxef/Plugin.h"

#include <atomic>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <variant>

// The plugin's settings, read from its ini, Options::baseIni. The custom ini
// beside it, Options::userIni, holds the player's changes, so an update writes
// over nothing of theirs. A key in neither file keeps the default the plugin
// wrote. A key the plugin does not make is never read, so a key an older
// version had, left in either file, does nothing.
//
// CommonLibF4's setting store reads both files once, as the game starts, and
// nothing reads them again while the game runs. Read a setting where it is
// used, never copy it out. Every bool, float and whole number is a Live one,
// so the MCM page can change it while game threads read it. The page also keeps
// the change in the custom ini, see Mcm.h.
//
// The plugin makes its settings as inline Live variables and hands them to the
// library through Gates and EverySetting below, or Numbers and EverySwitch. A
// setting left out of those is missing from the MCM page's answers.
namespace hxef::Settings
{
	// Where a setting sits in the ini, which is also its id on the MCM page.
	struct Named
	{
		std::string_view section;
		std::string_view key;
	};

	// A value as the ini writes it and the MCM page's changes are logged:
	// true or false, a whole number, or a float as {:g} prints it.
	[[nodiscard]] inline std::string Word(bool a_value) { return a_value ? "true" : "false"; }
	[[nodiscard]] inline std::string Word(std::int32_t a_value) { return std::format("{:d}", a_value); }
	[[nodiscard]] inline std::string Word(float a_value) { return std::format("{:g}", a_value); }

	// The ends of a number's MCM row, as config.json has them, so keep both in
	// step. The library's own rows are in xmake/texts.lua. An end left out is
	// open: the rules take any number on that side, whatever the row shows. A
	// value inside the ends that a rule reads as another, such as a share too
	// small to count, is that rule's own test on what Held gives. A switch
	// has none.
	template <class T>
	struct Ends
	{
		std::optional<T> low{};
		std::optional<T> high{};

		// What a number past an end reads as, such as a stepper's value that
		// changes nothing. Left out, it reads as the nearest end, as a
		// slider's does.
		std::optional<T> outside{};

		// What a float's NaN reads as. Left out, NaN is read as it is.
		std::optional<T> nan{};
	};

	// A setting the MCM page can change while game threads read it. Every
	// read and write goes through std::atomic_ref, so a hook reads the old
	// value or the new one and never half of each. A number may carry its
	// MCM row's ends, see Held.
	template <class T>
	class Live : public REX::TIniSetting<T>, public Named
	{
	public:
		Live(std::string_view a_section, std::string_view a_key, T a_default, Ends<T> a_ends = {}) :
			REX::TIniSetting<T>(a_section, a_key, a_default), Named{ a_section, a_key }, ends(a_ends)
		{
			// A low above its high is a slip in the plugin's table, named by a
			// debug build as the plugin loads.
			assert(!ends.low || !ends.high || !(*ends.high < *ends.low));
		}

		[[nodiscard]] T GetValue() const
		{
			return std::atomic_ref{ const_cast<T&>(this->m_value) }.load(std::memory_order_relaxed);
		}

		void SetValue(T a_value) { std::atomic_ref{ this->m_value }.store(a_value, std::memory_order_relaxed); }

		// The value kept within its ends: a number past an end reads as its
		// outside value or that end, NaN as its nan value or as it is, and a
		// float's -0 as 0, so no rule divides by it or prints it. With no
		// ends that is all it does. The 1 place a rule reads its number:
		//
		//   inline Live<float> fRangeFloor{ "Balance", "fRangeFloor", 0.75F, { .low = 0.0F, .high = 1.0F, .nan = 0.0F } };
		//   const auto floor = Settings::fRangeFloor.Held();
		[[nodiscard]] T Held() const
			requires(!std::is_same_v<T, bool>)
		{
			const auto value = GetValue();
			if constexpr (std::is_floating_point_v<T>) {
				if (std::isnan(value)) {
					return ends.nan.value_or(value);
				}
			}
			if (ends.low && value < *ends.low) {
				return ends.outside.value_or(*ends.low);
			}
			if (ends.high && value > *ends.high) {
				return ends.outside.value_or(*ends.high);
			}
			if constexpr (std::is_floating_point_v<T>) {
				if (value == T{}) {
					return T{};
				}
			}
			return value;
		}

		// The base ini's pass keeps its value as the default only. The pass
		// after it sees both files, so the value is set once, see Load in
		// Settings.cpp.
		void Load(void* a_data, bool a_isBase) override
		{
			if (a_isBase) {
				REX::Impl::IniSettingLoad<T>(a_data, section, key, this->m_valueDefault, this->m_valueDefault);
				return;
			}
			T value{};
			REX::Impl::IniSettingLoad<T>(a_data, section, key, value, this->m_valueDefault);
			SetValue(value);
		}

	private:
		Ends<T> ends;
	};

	// Any switch or number, as a list of settings in the ini's order names
	// it. Each names a setting, never nullptr.
	using Setting = std::variant<Live<bool>*, Live<std::int32_t>*, Live<float>*>;

	// The setting a feature row turns on with: a switch, on while it is true,
	// or a stepper, on at any value but 0. Made from a pointer to either, so a
	// row names its setting the same way for both. A stepper's 0 is its off
	// value, such as Vanilla.
	class Gate
	{
	public:
		constexpr Gate() noexcept = default;
		constexpr Gate(Live<bool>* a_switch) noexcept :
			onOff(a_switch)
		{}
		constexpr Gate(Live<std::int32_t>* a_stepper) noexcept :
			stepper(a_stepper)
		{}

		// False for a row with no setting, one that is always on.
		constexpr explicit operator bool() const noexcept { return onOff || stepper; }

		// The switch is true, or the stepper is not 0.
		[[nodiscard]] bool On() const { return onOff ? onOff->GetValue() : stepper->GetValue() != 0; }

		// Writes false or 0 in memory only, as a part left to another mod
		// does, see Patch::IsYielded.
		void SetOff() const
		{
			if (onOff) {
				onOff->SetValue(false);
			} else {
				stepper->SetValue(0);
			}
		}

		[[nodiscard]] constexpr const Named* Setting() const noexcept
		{
			return onOff ? static_cast<const Named*>(onOff) : stepper;
		}

		// Off as the ini writes it, false or 0, and the value as it stands.
		[[nodiscard]] constexpr std::string_view OffWord() const noexcept
		{
			return onOff ? std::string_view{ "false" } : std::string_view{ "0" };
		}
		[[nodiscard]] std::string Word() const
		{
			return onOff ? Settings::Word(onOff->GetValue()) : Settings::Word(stepper->GetValue());
		}

		// The switch, nullptr for a stepper, and the stepper, nullptr for a
		// switch.
		[[nodiscard]] constexpr Live<bool>*         Switch() const noexcept { return onOff; }
		[[nodiscard]] constexpr Live<std::int32_t>* Stepper() const noexcept { return stepper; }

		[[nodiscard]] constexpr bool operator==(const Gate&) const noexcept = default;

	private:
		Live<bool>*         onOff = nullptr;
		Live<std::int32_t>* stepper = nullptr;
	};

	// Reads both files, once as the game starts, then has the plugin read
	// its own, see OnSettingsRead. Run calls it before the log opens, so
	// Report says what was read afterwards.
	void Load();

	// Logs which files were read, the plugin's own lines, see
	// OnSettingsReport, a sLogLevel that is no level and the lock, then the
	// Settings line. Once, as the log opens.
	void Report();

	// Defined by the plugin, optional. Its own reading once both files are
	// read, as the game starts, such as a preset picked over their values. The
	// main log is not open yet, so it keeps what it would say for
	// OnSettingsReport.
	void OnSettingsRead();

	// Defined by the plugin, optional. Its own lines in Report, right after the
	// line that names the files read, before the sLogLevel warning and the
	// Settings line.
	void OnSettingsReport();

	// Logs the Settings line, SettingsLine below, then the lines of what is
	// left to other mods, what the plugin shares with them and what that
	// leaves of each setting while there is any, see Patch::Summary. With
	// a_always false those lines follow only when they read differently from
	// the last ones written, as after a change from the MCM page.
	void ReportLine(bool a_always = true);

	// Defined by the plugin, optional. Every setting as it stands on 1 line, in
	// the ini's order and spelling, "Settings: [Saving] iSaves=0 ...", which
	// ReportLine writes. LineFrom below writes it from the plugin's list. The
	// library's answer is LineFrom(EverySetting()).
	[[nodiscard]] std::string SettingsLine();

	// The Settings line from a_rows, the plugin's own settings in the ini's
	// order: each section's name as it starts and each setting as Shown
	// prints it, then the lock as it holds this session, see LockSwitch, then
	// [Log] with sLogLevel, bTraceLogs when EverySwitch lists it, and
	// iLogFiles, then [Presets] with sPreset for a plugin with presets, then
	// a_tail as it is. A row of [Log] in a_rows is left out there, since
	// [Log] comes after them.
	[[nodiscard]] std::string LineFrom(std::span<const Setting> a_rows, std::string_view a_tail = {});

	// A setting's value as the Settings line prints it. A switch or stepper
	// left to another mod says to whom, "false(A.dll)". Otherwise a switch
	// that is on, and any number, carries its mark while pieces it works
	// through are off: (no effect), or (some) while it still does part of its
	// job, see Patch::EffectOf. The summary after the line says which pieces.
	[[nodiscard]] std::string Shown(const Live<bool>& a_switch);
	[[nodiscard]] std::string Shown(const Live<std::int32_t>& a_number);
	[[nodiscard]] std::string Shown(const Live<float>& a_number);

	// Logs 1 change of a setting, whatever made it: "iSaves: 0 to 2, from the
	// MCM page." At info, or at the log's own level when that is higher, so no
	// level hides it.
	void LogChange(std::string_view a_key, std::string_view a_old, std::string_view a_new, std::string_view a_from);

	// The level the main log opens at, from sLogLevel. An unknown word reads
	// as info.
	[[nodiscard]] REX::ELogLevel LogLevel();

	// Whether a_word names a level, in any case.
	[[nodiscard]] bool IsLogLevel(std::string_view a_word);

	// The level the main log is at now, which the MCM page can change, or the
	// one it opens at before it is open.
	[[nodiscard]] REX::ELogLevel LogLevelNow();

	// Sets the main log to the page's level a_index on the spot. The page's
	// levels are the entries of LEVELS in LogLevel.cpp marked for it, in
	// config.json's order. The MCM page keeps the word with its other changes.
	void SetLogLevel(std::size_t a_index);

	// The page's level for the level the main log is at now. A level the page
	// does not list gives its nearest, critical gives error.
	[[nodiscard]] std::size_t LogLevelIndex();

	// The word for the level the main log is at now, as the Settings line
	// prints it and the custom ini keeps it.
	[[nodiscard]] std::string_view LogLevelWord();

	// The word for the level the base ini gives, the same way.
	[[nodiscard]] std::string_view LogLevelDefaultWord();

	// The custom ini, where the MCM page keeps the player's changes.
	[[nodiscard]] const std::filesystem::path& UserFile();

	// The base ini, the values as the plugin ships them.
	[[nodiscard]] const std::filesystem::path& BaseFile();

	// A file as the log names it, by its file name in UTF-8, such as
	// CSFT_custom.ini, or ? when it cannot be converted.
	[[nodiscard]] std::string FileName(const std::filesystem::path& a_file);

	// Defined by the plugin, optional. A file Keep and Drop write, as their
	// lines in the main log name it, or nothing for FileName, or for a plugin
	// with presets Presets::LogName. Called under the lock of Keep and Drop, so
	// it calls none of them and no ReadKept.
	[[nodiscard]] std::optional<std::string> PluginFileName(const std::filesystem::path& a_file);

	// Writes key=a_text under [a_section] in a_file, changing that key's line
	// alone, see Ini.h. A file that is not there yet is made, starting from
	// a_first. False when it cannot read the file it would change, the game
	// would not read the edit, or it cannot write.
	bool Keep(std::string_view a_section, std::string_view a_key, std::string_view a_text,
		const std::filesystem::path& a_file = UserFile(), std::string_view a_first = {});

	// Takes a_key's line out of [a_section] in a_file, so the value under it
	// stands, and logs whose value stands as a_stands names it, or the base
	// ini by its file name when a_stands is empty. No line is logged for a
	// key in the section Options::quietDrops names, nor for a plugin with
	// presets in [Presets]. A file without the line is left alone. A file that is not there is made
	// from a_first only when a_first is not empty. False as for Keep.
	bool Drop(std::string_view a_section, std::string_view a_key, const std::filesystem::path& a_file = UserFile(),
		std::string_view a_first = {}, std::string_view a_stands = {});

	// Takes the lines of every key of a_keys out of a_file in 1 write. How
	// many keys it took out, or nothing as for Keep.
	std::optional<std::size_t> DropAll(const std::filesystem::path& a_file, std::span<const Named* const> a_keys);

	// The whole text of a file Keep and Drop write, read under their lock, so
	// a read never meets a rename. False when the file is there but cannot be
	// read whole. No file gives an empty text.
	bool ReadKept(const std::filesystem::path& a_file, std::string& a_text);

	// Log. Read once, as the log is opened. The MCM page sets the level and
	// switches the trace logs on the spot, see SetLogLevel and Trace::Switch.
	// The library makes these 3, so every plugin has them under [Log].
	// xmake/texts.lua writes their ini lines and MCM rows, so keep both in
	// step.

	// What the main log writes: trace, debug, info, warning or error. Info is
	// what the plugin says about itself. Debug adds a line for each recheck
	// that finds nothing changed, and CommonLibF4's own lines.
	inline REX::TIniSetting<std::string> sLogLevel{ "Log", "sLogLevel", "info" };

	// Whether the trace logs are written, see Trace.h. They grow fast, so they
	// are off unless a bug is being reported.
	inline Live<bool> bTraceLogs{ "Log", "bTraceLogs", false };

	// How many files each log keeps, its own file counted in, see Log.h.
	// Counts as 1 to 10: 2 keeps <name>.log and <name>.1.log, 1 keeps no
	// earlier start. Read once, as the main log opens, so a change acts at the
	// next start.
	inline Live<std::int32_t> iLogFiles{ "Log", "iLogFiles", 2, { .low = 1, .high = 10 } };

	// Presets. The preset the main MCM page picked, by its file name without
	// .ini, empty for Default, kept in the custom ini. Read only for a plugin
	// with Options::presets, see hxef/Presets.h.
	inline constexpr Named PRESET_KEY{ "Presets", "sPreset" };
	inline REX::TIniSetting<std::string> sPreset{ PRESET_KEY.section, PRESET_KEY.key, "" };

	// A number the MCM page shows: a float, or a whole number where the
	// setting only takes whole steps.
	using Number = std::variant<Live<float>*, Live<std::int32_t>*>;

	// Defined by the plugin, optional. Every switch and number in its ini, in
	// the ini's order, but LockSwitch, and &hxef::Settings::bTraceLogs where
	// its page has that row, such as { &iSaves, &bSaveNoDisease }. The
	// library's answers to Numbers, EverySwitch and SettingsLine read it, so a
	// plugin lists its settings once.
	[[nodiscard]] std::span<const Setting> EverySetting();

	// Defined by the plugin, optional. The switches and steppers its feature
	// rows turn on with, and every number, in the ini's order, for Report and
	// the MCM page. The library's answer to Numbers is the numbers of
	// EverySetting, in its order.
	[[nodiscard]] std::span<const Gate>   Gates();
	[[nodiscard]] std::span<const Number> Numbers();

	// Defined by the plugin, optional. Every switch in its ini, those of Gates
	// among them, but LockSwitch. The page can read and switch [Log] bTraceLogs
	// only when the plugin lists &hxef::Settings::bTraceLogs here. The
	// library's answer is the switches of EverySetting, in its order.
	[[nodiscard]] std::span<Live<bool>* const> EverySwitch();

	// Defined by the plugin, optional. The plugin's master switch, which turns
	// every hook off, or nullptr for a plugin with none.
	[[nodiscard]] Live<bool>* MasterSwitch();

	// False only while the master switch is off. True for a plugin with none.
	[[nodiscard]] inline bool MasterOn()
	{
		const auto* on = MasterSwitch();
		return !on || on->GetValue();
	}

	// Defined by the plugin, optional. The switch that locks the MCM page, such
	// as [Menu] bLockSettings, or nullptr for none, see Mcm.h. Locked holds
	// from a true read at game start, or from Lock, to the next start.
	[[nodiscard]] Live<bool>* LockSwitch();
	[[nodiscard]] bool        Locked();
	void                      Lock();

	// Whether a_id names a_setting as the MCM page and a script write it,
	// key:section, such as iSaves:Saving. In any case, since Papyrus keeps 1
	// spelling of each text for the whole game, so a script's id can arrive
	// as isaves:saving.
	[[nodiscard]] bool IsIdOf(const Named& a_setting, std::string_view a_id);

	// The switch a_id names, any switch of EverySwitch, or nullptr for an id
	// the plugin does not know.
	[[nodiscard]] Live<bool>* SwitchById(std::string_view a_id);

	// The switch or number a_key names without its section, such as iSaves,
	// any of them, or nullptr.
	[[nodiscard]] const Named* SettingByKey(std::string_view a_key);

	// Sets each number of Numbers, and iLogFiles, that its MCM row cannot
	// show to what Held reads it as, so the row, the rules and the Settings
	// line read the same value. In memory only, so the custom ini keeps what
	// was typed. 1 line for each through LogChange. a_only holds just that
	// setting. How many it held.
	std::size_t HoldInRange(const Named* a_only = nullptr);

	// Puts each setting of a_settings back to its default, the base ini's
	// value. A switch or stepper left to another mod stays off, as the page
	// leaves it, see Patch::IsYielded. With a_asPageChanges each change is
	// kept and logged as a change from the MCM page, see Mcm.h, and the
	// plugin's Followed hears it. Otherwise it changes memory only, and the
	// caller writes the files. How many changed.
	std::size_t ResetToDefaults(std::span<const Setting> a_settings, bool a_asPageChanges);

	// Sets a_setting to a_value as a change from the MCM page does: on the
	// spot, then kept in the custom ini, or the file Mcm::PluginDestination
	// names, once it has stood for half a second, with its change line, and
	// the plugin's Followed hears it. MCM draws its pages again at the next
	// frame, so the row shows the new value while MCM stays open. For a
	// setting the plugin's own code moves, such as many sliders set from 1.
	// It asks no lock, so the caller is reached only through a change the
	// lock let pass. A switch or stepper left to another mod stays off, as
	// the page leaves it. Whether it changed.
	// The write comes with a frame of the main or pause menu and its line
	// says "from the MCM page", so call it only from a change the page made.
	bool SetAndKeep(Live<bool>& a_setting, bool a_value);
	bool SetAndKeep(Live<std::int32_t>& a_setting, std::int32_t a_value);
	bool SetAndKeep(Live<float>& a_setting, float a_value);

	// The number a_id names, a float or a whole number as T asks, or nullptr
	// for an id the plugin does not know or a number of the other kind.
	template <class T>
	[[nodiscard]] Live<T>* NumberById(std::string_view a_id)
	{
		for (const auto& number : Numbers()) {
			auto* const* live = std::get_if<Live<T>*>(&number);
			if (live && IsIdOf(**live, a_id)) {
				return *live;
			}
		}
		return nullptr;
	}
}
