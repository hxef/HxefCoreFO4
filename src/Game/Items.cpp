#include "hxef/Items.h"

namespace hxef::Items
{
	bool PlayersList(const RE::BGSInventoryList* a_list)
	{
		return a_list && a_list->owner == RE::ObjectRefHandle{ RE::PlayerCharacter::GetPlayerHandle() };
	}

	const RE::TESActorBase* EssentialHolder(const RE::BGSInventoryList* a_list)
	{
		if (!a_list) {
			return nullptr;
		}
		const auto owner = a_list->owner.get();
		if (!owner) {
			return nullptr;
		}

		// A leveled actor is a copy of its record, so the flag is read from
		// the record it was made from.
		const RE::TESActorBase* base = nullptr;
		if (owner->extraList) {
			if (const auto* leveled = owner->extraList->GetByType<RE::ExtraLeveledCreature>()) {
				base = leveled->originalBase;
			}
		}
		if (!base) {
			const auto* object = owner->GetObjectReference();
			if (object && object->Is(RE::ENUM_FORM_ID::kNPC_)) {
				base = static_cast<const RE::TESNPC*>(object);
			}
		}
		return base && base->IsEssential() ? base : nullptr;
	}

	RE::TESObjectREFR* MerchantChest(RE::Actor& a_trader)
	{
		a_trader.UpdateVendorFaction();
		const auto* faction = a_trader.vendorFaction;
		return faction ? faction->vendorData.merchantContainer : nullptr;
	}
}
