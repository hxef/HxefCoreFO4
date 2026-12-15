#pragma once

#include <RE/Fallout.h>

#include <cstdint>
#include <unordered_set>

// What kind of item a record is, read from its own fields and from the forms
// vanilla's default objects name, never from a list of forms or editor IDs, so
// a mod's own items and a total conversion sort the same way. Each read is the
// same on OG and 1.11.240 unless it says otherwise.
namespace hxef::ItemKinds
{
	// Whether a_type is a record a ref holds in its inventory and a leveled
	// item list hands out: WEAP, ARMO, AMMO, ALCH, MISC, BOOK, NOTE or KEYM.
	[[nodiscard]] constexpr bool Inventory(RE::ENUM_FORM_ID a_type) noexcept
	{
		using enum RE::ENUM_FORM_ID;
		switch (a_type) {
		case kWEAP:
		case kARMO:
		case kAMMO:
		case kALCH:
		case kMISC:
		case kBOOK:
		case kNOTE:
		case kKEYM:
			return true;
		default:
			return false;
		}
	}

	// Whether a weapon of a_type is thrown or placed: a grenade or a mine.
	[[nodiscard]] constexpr bool Thrown(RE::WEAPON_TYPE a_type) noexcept
	{
		return a_type == RE::WEAPON_TYPE::kGrenade || a_type == RE::WEAPON_TYPE::kMine;
	}

	// Whether a_weapon is thrown or placed, by its record's type.
	[[nodiscard]] bool Thrown(const RE::TESObjectWEAP& a_weapon);

	// a_armor's armor rating on its record, 0 for clothing such as a hat.
	[[nodiscard]] std::uint32_t ArmorRating(const RE::TESObjectARMO& a_armor);

	// The flags of an ALCH record's ENIT, kept in memory as the file has
	// them. Vanilla's food test reads FOOD_FLAG on both games. 27 chems
	// carry it too.
	inline constexpr std::uint32_t FOOD_FLAG = 0x2;
	inline constexpr std::uint32_t MEDICINE_FLAG = 0x10000;

	// Whether a_item has the food flag, or the medicine flag, on its record.
	[[nodiscard]] bool Food(const RE::AlchemyItem& a_item);
	[[nodiscard]] bool Medicine(const RE::AlchemyItem& a_item);

	// a_ammo's charge, above 0 for a fusion core and other ammo that runs
	// down, 0 for any other.
	[[nodiscard]] std::uint32_t Charge(const RE::TESAmmo& a_ammo);

	// Whether a_misc scraps into components, as junk does.
	[[nodiscard]] bool HasComponents(const RE::TESObjectMISC& a_misc);

	// Every MISC an object mod names as its loose mod, the item a weapon or
	// armor mod is in an inventory. Read from every mod in the load order,
	// once game data has loaded.
	[[nodiscard]] std::unordered_set<const RE::TESObjectMISC*> LooseMods();

	// The keywords a_form carries, for the item types that carry any: WEAP,
	// ARMO, AMMO, ALCH, MISC, KEYM and BOOK. nullptr for any other, such as
	// a NOTE.
	[[nodiscard]] const RE::BGSKeywordForm* Keywords(const RE::TESForm& a_form);

	// Whether a_form carries a_keyword on its record. False for no keyword.
	[[nodiscard]] bool HasKeyword(const RE::TESForm& a_form, const RE::BGSKeyword* a_keyword);

	// Whether a_form has a name the player can see, spaces alone being none.
	[[nodiscard]] bool HasName(const RE::TESForm& a_form);

	// Whether a_form's record carries the flag Non-Playable, 0x04, as the
	// VR workshop's weapons do.
	[[nodiscard]] bool NonPlayable(const RE::TESForm& a_form);

	// The form of vanilla's default object row a_row, as Gold or the chem
	// keyword, as a T of exactly that type, or nullptr when the row names
	// nothing or another type. A plugin that points the row elsewhere is
	// followed. OG's table has 2 rows fewer, which the fork's lookup knows.
	template <class T>
	[[nodiscard]] T* DefaultObject(RE::DEFAULT_OBJECT a_row)
	{
		const auto* defaults = RE::BGSDefaultObjectManager::GetSingleton();
		auto* form = defaults ? defaults->GetDefaultObject(a_row) : nullptr;
		return form && form->GetFormType() == T::FORM_ID ? static_cast<T*>(form) : nullptr;
	}

	// The checks.
	static_assert(Inventory(RE::ENUM_FORM_ID::kWEAP) && Inventory(RE::ENUM_FORM_ID::kKEYM) && Inventory(RE::ENUM_FORM_ID::kNOTE));
	static_assert(!Inventory(RE::ENUM_FORM_ID::kLVLI) && !Inventory(RE::ENUM_FORM_ID::kCOBJ) && !Inventory(RE::ENUM_FORM_ID::kCMPO));
	static_assert(Thrown(RE::WEAPON_TYPE::kGrenade) && Thrown(RE::WEAPON_TYPE::kMine));
	static_assert(!Thrown(RE::WEAPON_TYPE::kGun) && !Thrown(RE::WEAPON_TYPE::kOneHandSword) && !Thrown(RE::WEAPON_TYPE::kNone));
	static_assert((FOOD_FLAG & MEDICINE_FLAG) == 0);
}
