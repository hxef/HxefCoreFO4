#pragma once

#include <RE/Fallout.h>

#include <cstddef>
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

	// Who an actor is to the player, the first that fits in this order.
	enum class Side : std::uint8_t
	{
		kNone,
		kPlayer,
		kTeammate,  // the flag FollowersScript sets for a companion and Dogmeat, kept while one waits
		kSettler,   // PlayerOwned, set by WorkshopParent's assignment and cleared at a removal or a death
	};

	// a_actor's Side. A settler a mod ties to a workshop without
	// WorkshopParent never gets the value and counts as kNone.
	[[nodiscard]] inline Side SideOf(const RE::Actor& a_actor)
	{
		if (a_actor.IsPlayerRef()) {
			return Side::kPlayer;
		}
		if (a_actor.IsPlayerTeammate()) {
			return Side::kTeammate;
		}
		return PlayerOwned(a_actor) ? Side::kSettler : Side::kNone;
	}

	// The layout the 2 reads take from CommonLibF4, the same on OG and AE:
	// the teammate flag in the actor's flags and the slot of
	// WorkshopPlayerOwned in vanilla's table of actor values.
	static_assert(offsetof(RE::Actor, niFlags) == 0x2D0);
	static_assert(offsetof(RE::ActorValue, workshopPlayerOwned) == 0x3A0);
	static_assert(RE::ID::ActorValue::Singleton.ae() == 2189587 && RE::ID::ActorValue::Singleton.og() == 405390);

	// The Rads actor value, nullptr while vanilla has none.
	[[nodiscard]] const RE::ActorValueInfo* RadsValue();

	// Adds a_rads rads to a_actor as a food's own rad effect does: as damage,
	// which on Rads counts up. Nothing for 0 or less, or without the value.
	void AddRads(RE::Actor& a_actor, float a_rads);

	// Whether a_actor holds a_perk, as vanilla's HasPerk condition answers it
	// for a recipe or an effect. A mod can answer that condition through a
	// DLL that writes its own function into the engine's table, and
	// GetPerkRank would then say no. The table is read at every call, so a
	// function written there later counts. GetPerkRank only when the table
	// has none.
	[[nodiscard]] bool HasPerk(RE::Actor& a_actor, const RE::BGSPerk& a_perk);

	// Vanilla's regeneration a second of a value such as Health or Rads:
	// a_rate percent (HealRate, RadHealthRate) of a_base, its permanent
	// value, times a_mult percent (HealRateMult). Vanilla restores only while
	// the amount is above 0, so never below 0.
	[[nodiscard]] constexpr float RegenPerSecond(float a_rate, float a_mult, float a_base)
	{
		const float amount = a_rate / 100.0F * a_mult / 100.0F * a_base;
		return amount > 0.0F ? amount : 0.0F;
	}
}
