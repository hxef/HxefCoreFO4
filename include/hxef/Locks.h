#pragma once

#include "hxef/Forms.h"

#include <RE/Fallout.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>

// A ref's lock as it stands now, a door's or a container's: whether it is
// locked, its level and the key that opens it. The same layout on OG and AE.
namespace hxef::Locks
{
	// The levels by xEdit's names. A pick opens None (0), Novice (25),
	// Advanced (50), Expert (75) and Master (100), whatever the perk rank.
	// Above Master come Requires Terminal (253), Inaccessible (254) and
	// Requires Key (255). Barred and Chained lie above Master too.
	inline constexpr std::uint8_t NOVICE = 25;
	inline constexpr std::uint8_t ADVANCED = 50;
	inline constexpr std::uint8_t EXPERT = 75;
	inline constexpr std::uint8_t MASTER = 100;
	inline constexpr std::uint8_t TERMINAL = 253;
	inline constexpr std::uint8_t INACCESSIBLE = 254;
	inline constexpr std::uint8_t KEY_ONLY = 255;

	// A lock as it stands.
	struct Lock
	{
		bool              locked = false;
		std::uint8_t      level = 0;      // the record's or the ref's level byte, 0 while unlocked
		const RE::TESKey* key = nullptr;  // the key form the lock names, nothing for none
	};

	// The lock data of a_ref, nullptr for a ref with none.
	[[nodiscard]] inline const RE::REFR_LOCK* LockOf(const RE::TESObjectREFR& a_ref)
	{
		const auto* extra = Forms::Extra<RE::ExtraLock>(a_ref);
		return extra ? extra->lock : nullptr;
	}

	// a_lock as it stands, locked only while its locked flag is set. The
	// level is the byte the record or the ref holds. A leveled lock is not
	// worked out from the player's level, see Level for that.
	[[nodiscard]] inline Lock Read(const RE::REFR_LOCK& a_lock)
	{
		if ((a_lock.flags & std::to_underlying(RE::REFR_LOCK::Flags::kLocked)) == 0) {
			return Lock{};
		}
		return Lock{ .locked = true, .level = a_lock.baseLevel, .key = a_lock.key };
	}

	// a_ref's lock as it stands, unlocked for a ref with no lock data.
	[[nodiscard]] inline Lock Of(const RE::TESObjectREFR& a_ref)
	{
		const auto* lock = LockOf(a_ref);
		return lock ? Read(*lock) : Lock{};
	}

	// a_ref's lock level as vanilla works it out, through
	// REFR_LOCK::GetLockLevel with a_ref as the owner: the base level, and
	// for a leveled lock that needs no key a game setting times a_ref's calc
	// level added, at most 99, turned into vanilla's level by its own table.
	// Nothing for a ref with no lock data, or on a game whose Address
	// Library lacks the function.
	[[nodiscard]] std::optional<RE::LOCK_LEVEL> Level(const RE::TESObjectREFR& a_ref);

	// The layout these reads take from CommonLibF4, the same on OG and AE.
	static_assert(offsetof(RE::ExtraLock, lock) == 0x18);
	static_assert(offsetof(RE::REFR_LOCK, baseLevel) == 0x00);
	static_assert(offsetof(RE::REFR_LOCK, key) == 0x08);
	static_assert(offsetof(RE::REFR_LOCK, flags) == 0x10);
	static_assert(std::to_underlying(RE::REFR_LOCK::Flags::kLocked) == 0x1);
	static_assert(RE::ExtraLock::TYPE == RE::EXTRA_DATA_TYPE::kLock);
}
