#include "hxef/Locks.h"

// Level of Locks.h.
namespace hxef::Locks
{
	namespace
	{
		// The fork names this function on AE only, so the library keeps both
		// sides here, a row for the fork's next batch. The lead read both
		// bodies in IDA, the same line for line.
		constexpr RE::RuntimeID GET_LOCK_LEVEL{ RE::ID::REFR_LOCK::GetLockLevel.ae(), 782953 };

		using GetLockLevel_t = RE::LOCK_LEVEL(RE::REFR_LOCK* a_lock, RE::TESObjectREFR* a_owner);
	}

	std::optional<RE::LOCK_LEVEL> Level(const RE::TESObjectREFR& a_ref)
	{
		const auto* lock = LockOf(a_ref);
		if (!lock || !GET_LOCK_LEVEL.has()) {
			return std::nullopt;
		}
		// Vanilla's function only reads the lock and the ref, though its
		// arguments are not const.
		const auto getLockLevel = reinterpret_cast<GetLockLevel_t*>(GET_LOCK_LEVEL.address());
		return getLockLevel(const_cast<RE::REFR_LOCK*>(lock), const_cast<RE::TESObjectREFR*>(&a_ref));
	}
}
