#include "hxef/ItemKinds.h"

#include "hxef/Forms.h"

#include <string_view>

namespace hxef::ItemKinds
{
	bool Thrown(const RE::TESObjectWEAP& a_weapon)
	{
		return Thrown(a_weapon.weaponData.type.get());
	}

	std::uint32_t ArmorRating(const RE::TESObjectARMO& a_armor)
	{
		return a_armor.armorData.rating;
	}

	bool Food(const RE::AlchemyItem& a_item)
	{
		return (a_item.data.flags & FOOD_FLAG) != 0;
	}

	bool Medicine(const RE::AlchemyItem& a_item)
	{
		return (a_item.data.flags & MEDICINE_FLAG) != 0;
	}

	// AMMO_DATA's health +0x08 is the same on OG, read in OG's TESAmmo Load.
	std::uint32_t Charge(const RE::TESAmmo& a_ammo)
	{
		return a_ammo.data.health;
	}

	bool HasComponents(const RE::TESObjectMISC& a_misc)
	{
		return a_misc.componentData && !a_misc.componentData->empty();
	}

	std::unordered_set<const RE::TESObjectMISC*> LooseMods()
	{
		std::unordered_set<const RE::TESObjectMISC*> loose;
		if (!g_dataHandler) {
			return loose;
		}
		for (auto* mod : g_dataHandler->GetFormArray<RE::BGSMod::Attachment::Mod>()) {
			if (const auto* item = mod ? mod->GetLooseMod() : nullptr) {
				loose.insert(item);
			}
		}
		return loose;
	}

	const RE::BGSKeywordForm* Keywords(const RE::TESForm& a_form)
	{
		// Each by its own type, so no cast through the game's type info.
		switch (a_form.GetFormType()) {
		case RE::ENUM_FORM_ID::kWEAP:
			return static_cast<const RE::TESObjectWEAP*>(&a_form);
		case RE::ENUM_FORM_ID::kARMO:
			return static_cast<const RE::TESObjectARMO*>(&a_form);
		case RE::ENUM_FORM_ID::kAMMO:
			return static_cast<const RE::TESAmmo*>(&a_form);
		case RE::ENUM_FORM_ID::kALCH:
			return static_cast<const RE::AlchemyItem*>(&a_form);
		case RE::ENUM_FORM_ID::kMISC:
		case RE::ENUM_FORM_ID::kKEYM:
			return static_cast<const RE::TESObjectMISC*>(&a_form);
		case RE::ENUM_FORM_ID::kBOOK:
			return static_cast<const RE::TESObjectBOOK*>(&a_form);
		default:
			return nullptr;
		}
	}

	bool HasKeyword(const RE::TESForm& a_form, const RE::BGSKeyword* a_keyword)
	{
		const auto* keywords = a_keyword ? Keywords(a_form) : nullptr;
		return keywords && keywords->HasKeyword(a_keyword);
	}

	bool HasName(const RE::TESForm& a_form)
	{
		const std::string_view name = RE::TESFullName::GetFullName(a_form);
		return name.find_first_not_of(' ') != std::string_view::npos;
	}

	bool NonPlayable(const RE::TESForm& a_form)
	{
		return (a_form.GetFormFlags() & 0x4) != 0;
	}
}
