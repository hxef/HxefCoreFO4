#pragma once

#include <RE/Fallout.h>

#include <cstdint>
#include <type_traits>
#include <utility>

// What a ref carries, read as vanilla reads it.
namespace hxef::Items
{
	// Runs a_work on the entry of a_object in a_ref's inventory, under the
	// list's read lock, as vanilla reads it. Gives a_work's answer, or true
	// for a work that answers nothing. a_work must not change the list or
	// wait for another lock. False, and a_work never runs, when a_ref has no
	// inventory list or holds no a_object. It stops at the first entry of
	// a_object, see Count for all of them.
	template <class Work>
	bool Entry(const RE::TESObjectREFR& a_ref, const RE::TESBoundObject& a_object, Work&& a_work)
	{
		auto* list = a_ref.inventoryList;
		if (!list) {
			return false;
		}
		const RE::BSAutoReadLock l{ list->rwLock };
		for (auto& item : list->data) {
			if (item.object != &a_object) {
				continue;
			}
			if constexpr (std::is_void_v<decltype(std::forward<Work>(a_work)(item))>) {
				std::forward<Work>(a_work)(item);
				return true;
			} else {
				return static_cast<bool>(std::forward<Work>(a_work)(item));
			}
		}
		return false;
	}

	// How many of a_object a_ref holds, every stack of every entry of it
	// added up under the list's read lock. 0 with no inventory list or no
	// entry.
	[[nodiscard]] inline std::uint32_t Count(const RE::TESObjectREFR& a_ref, const RE::TESBoundObject& a_object)
	{
		auto* list = a_ref.inventoryList;
		if (!list) {
			return 0;
		}
		std::uint32_t            count = 0;
		const RE::BSAutoReadLock l{ list->rwLock };
		for (const auto& item : list->data) {
			if (item.object == &a_object) {
				count += item.GetCount();
			}
		}
		return count;
	}

	// Whether a_list is the player's own inventory.
	[[nodiscard]] bool PlayersList(const RE::BGSInventoryList* a_list);

	// The actor record of whoever holds a_list when that record is essential:
	// the record a leveled actor was made from, else the ref's own. nullptr
	// for a list of no actor, or of one that is not essential.
	[[nodiscard]] const RE::TESActorBase* EssentialHolder(const RE::BGSInventoryList* a_list);

	// The chest of the faction a_trader sells for, once vanilla has worked
	// that faction out again, as it does before the barter menu opens.
	// nullptr for a trader with no vendor faction, or a faction with no
	// chest, whose stock is in chests linked to the trader instead.
	[[nodiscard]] RE::TESObjectREFR* MerchantChest(RE::Actor& a_trader);
}
