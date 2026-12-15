#pragma once

#include <RE/Fallout.h>

#include <cstdint>
#include <optional>
#include <string_view>

// Vanilla's names, settings and values that every plugin of hxef reads the
// same way. Each is read live where it is used, so a mod's change counts, and
// each gives nothing where vanilla has nothing yet, as before game data has
// loaded.
namespace hxef::Vanilla
{
	// -------------------------------------------------------------------
	// Names
	// -------------------------------------------------------------------

	// The master file, which always loads first, so a raw ID below 0x01000000
	// is a form of it.
	inline constexpr std::string_view MASTER = "Fallout4.esm";

	// HC_Manager in Fallout4.esm, the quest that runs Survival's needs, and
	// the script on it.
	inline constexpr RE::TESFormID SURVIVAL_QUEST = 0x80E;
	inline constexpr const char*   SURVIVAL_SCRIPT = "Hardcore:HC_ManagerScript";

	// -------------------------------------------------------------------
	// Game settings
	// -------------------------------------------------------------------

	// The game setting a_name, such as "fLethalRads", or nullptr when it is
	// gone or is not of a_type. Vanilla types a setting by the first letter
	// of its name, so a setting whose name starts with f is a float. For a
	// caller that keeps the setting to read it later.
	[[nodiscard]] RE::Setting* GameSetting(std::string_view a_name, RE::Setting::SETTING_TYPE a_type);

	// The value of the game setting a_name, read now. Nothing, or an empty
	// text, when it is gone or is not of that type.
	[[nodiscard]] std::optional<float>        GameFloat(std::string_view a_name);
	[[nodiscard]] std::optional<std::int32_t> GameInt(std::string_view a_name);
	[[nodiscard]] std::string_view            GameText(std::string_view a_name);

	// The setting a_name of Fallout 4's own ini files, or nullptr when
	// vanilla has none of that name or it is not of a_type. a_name is the
	// whole name as the game spells it, with its ":Section" where it has one:
	// "fKeyboardRepeatDelay:Controls", but "bSaveOnRest".
	// The settings Fallout4Prefs.ini holds are looked at first, then those of
	// Fallout4.ini with its custom file.
	[[nodiscard]] RE::Setting* IniSetting(std::string_view a_name, RE::Setting::SETTING_TYPE a_type);

	// Its value, read now, or nothing:
	//
	//   const auto delay = Vanilla::IniFloat("fKeyboardRepeatDelay:Controls"sv).value_or(0.3F);
	[[nodiscard]] std::optional<bool>  IniSwitch(std::string_view a_name);
	[[nodiscard]] std::optional<float> IniFloat(std::string_view a_name);

	// -------------------------------------------------------------------
	// The calendar
	// -------------------------------------------------------------------

	// The game days passed, GameDaysPassed, nothing without the calendar or
	// that global.
	[[nodiscard]] std::optional<float> DaysPassed();

	// The game hours passed, the days passed times 24. Nothing without the
	// calendar. Without GameDaysPassed it is 24, as CommonLibF4 counts it.
	[[nodiscard]] std::optional<float> HoursPassed();

	// The hour of the game day, GameHour, nothing without the calendar or
	// that global.
	[[nodiscard]] std::optional<float> GameHour();

	// The game seconds per real second, TimeScale, nothing without the
	// calendar or that global.
	[[nodiscard]] std::optional<float> TimeScale();

	// -------------------------------------------------------------------
	// The player
	// -------------------------------------------------------------------

	// Whether the game is played on Survival, false while there is no
	// player.
	[[nodiscard]] bool InSurvival();
	[[nodiscard]] bool InSurvival(RE::PlayerCharacter& a_player);

	// Whether a_ref belongs to the player, by the actor value
	// WorkshopPlayerOwned above 0, as a workbench of a settlement the player
	// owns or a settler of one. The value is built in, no plugin has a form
	// for it.
	[[nodiscard]] bool PlayerOwned(const RE::TESObjectREFR& a_ref);

	// The Rads actor value, nullptr while vanilla has none.
	[[nodiscard]] const RE::ActorValueInfo* RadsValue();

	// Adds a_rads rads to a_actor as a food's own rad effect does: as damage,
	// which on Rads counts up. Nothing for 0 or less, or without the value.
	void AddRads(RE::Actor& a_actor, float a_rads);
}
