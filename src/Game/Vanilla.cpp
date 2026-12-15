#include "hxef/Vanilla.h"

#include <utility>

namespace hxef::Vanilla
{
	namespace
	{
		// a_global's value, nothing without it.
		std::optional<float> ValueOf(const RE::TESGlobal* a_global)
		{
			return a_global ? std::optional{ a_global->GetValue() } : std::nullopt;
		}
	}

	RE::Setting* GameSetting(std::string_view a_name, RE::Setting::SETTING_TYPE a_type)
	{
		auto* settings = RE::GameSettingCollection::GetSingleton();
		auto* setting = settings ? settings->GetSetting(a_name) : nullptr;
		return setting && setting->GetType() == a_type ? setting : nullptr;
	}

	std::optional<float> GameFloat(std::string_view a_name)
	{
		const auto* setting = GameSetting(a_name, RE::Setting::SETTING_TYPE::kFloat);
		return setting ? std::optional{ setting->GetFloat() } : std::nullopt;
	}

	std::optional<std::int32_t> GameInt(std::string_view a_name)
	{
		const auto* setting = GameSetting(a_name, RE::Setting::SETTING_TYPE::kInt);
		return setting ? std::optional{ setting->GetInt() } : std::nullopt;
	}

	std::string_view GameText(std::string_view a_name)
	{
		const auto* setting = GameSetting(a_name, RE::Setting::SETTING_TYPE::kString);
		return setting ? setting->GetString() : std::string_view{};
	}

	RE::Setting* IniSetting(std::string_view a_name, RE::Setting::SETTING_TYPE a_type)
	{
		auto* setting = RE::GetINISetting(a_name);
		return setting && setting->GetType() == a_type ? setting : nullptr;
	}

	std::optional<bool> IniSwitch(std::string_view a_name)
	{
		const auto* setting = IniSetting(a_name, RE::Setting::SETTING_TYPE::kBinary);
		return setting ? std::optional{ setting->GetBinary() } : std::nullopt;
	}

	std::optional<float> IniFloat(std::string_view a_name)
	{
		const auto* setting = IniSetting(a_name, RE::Setting::SETTING_TYPE::kFloat);
		return setting ? std::optional{ setting->GetFloat() } : std::nullopt;
	}

	std::optional<float> DaysPassed()
	{
		const auto* calendar = RE::Calendar::GetSingleton();
		return calendar ? ValueOf(calendar->gameDaysPassed) : std::nullopt;
	}

	std::optional<float> HoursPassed()
	{
		const auto* calendar = RE::Calendar::GetSingleton();
		return calendar ? std::optional{ calendar->GetHoursPassed() } : std::nullopt;
	}

	std::optional<float> GameHour()
	{
		const auto* calendar = RE::Calendar::GetSingleton();
		return calendar ? ValueOf(calendar->gameHour) : std::nullopt;
	}

	std::optional<float> TimeScale()
	{
		const auto* calendar = RE::Calendar::GetSingleton();
		return calendar ? ValueOf(calendar->timeScale) : std::nullopt;
	}

	bool InSurvival()
	{
		auto* player = RE::PlayerCharacter::GetSingleton();
		return player && InSurvival(*player);
	}

	bool InSurvival(RE::PlayerCharacter& a_player)
	{
		return a_player.GetDifficultyLevel() == RE::DifficultyLevel::kTrueSurvival;
	}

	bool PlayerOwned(const RE::TESObjectREFR& a_ref)
	{
		const auto* values = RE::ActorValue::GetSingleton();
		return values && values->workshopPlayerOwned && a_ref.GetActorValue(*values->workshopPlayerOwned) > 0.0F;
	}

	const RE::ActorValueInfo* RadsValue()
	{
		const auto* values = RE::ActorValue::GetSingleton();
		return values ? values->rads : nullptr;
	}

	void AddRads(RE::Actor& a_actor, float a_rads)
	{
		if (const auto* rads = RadsValue(); rads && a_rads > 0.0F) {
			a_actor.ModActorValue(RE::ACTOR_VALUE_MODIFIER::kDamage, *rads, a_rads);
		}
	}

	bool HasPerk(RE::Actor& a_actor, const RE::BGSPerk& a_perk)
	{
		auto* const perk = const_cast<RE::BGSPerk*>(&a_perk);
		const auto  entry = std::to_underlying(RE::SCRIPT_OUTPUT::kScript_HasPerk);
		auto* const condition = RE::SCRIPT_FUNCTION::GetScriptFunctions()[entry].conditionFunction;
		if (!condition) {
			return a_actor.GetPerkRank(perk) != 0;
		}
		RE::ConditionCheckParams params;
		params.actionRef = &a_actor;
		float result = 0.0F;
		condition(params, perk, nullptr, result);
		return result != 0.0F;
	}
}
