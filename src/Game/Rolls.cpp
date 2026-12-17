#include "hxef/Rolls.h"

#include "hxef/Save.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>

// The 5 places of Rolls.h and their hooks.
namespace hxef::Rolls
{
	namespace
	{
		using Patch::AE;
		using Patch::CallSite;
		using Patch::OG;

		// The fork names none of these functions but CalculateCurrentFormList,
		// and that one on AE only, so the library keeps both sides here. Each
		// is a row for the fork's next batch. The lead read every pair but
		// CalculateCurrentFormList in IDA on both exes: the same callers and
		// the same call offsets. CalculateCurrentFormList's OG ID is the
		// public name table's, and the death roll's call reaches it on both
		// exes.
		constexpr RE::RuntimeID INIT_STARTING_INVENTORY{ 2200959, 69131 };
		constexpr RE::RuntimeID ADD_LEVELED_OBJECTS{ 2200957, 44391 };
		constexpr RE::RuntimeID ADD_DEATH_ITEMS{ 2229588, 708753 };
		constexpr RE::RuntimeID ADD_DEATH_ITEM_LIST{ 2230799, 1331946 };
		constexpr RE::RuntimeID KILL_IMPL{ 2230339, 319011 };
		constexpr RE::RuntimeID RESET_INVENTORY{ 2229723, 1265261 };
		constexpr RE::RuntimeID CALCULATE_CURRENT_FORM_LIST{ RE::ID::TESLeveledList::CalculateCurrentFormList.ae(), 603811 };

		// Each call site, its offset read on both exes. The roll before the
		// hand over runs also when it gave nothing, so the hand over hears
		// an empty roll too.
		constexpr CallSite HAND_OVER{ AE{ INIT_STARTING_INVENTORY.ae(), 0x3D2 }, OG{ INIT_STARTING_INVENTORY.og(), 0x380 }, "hand over" };
		constexpr CallSite OWN_DEATH_ITEM{ AE{ ADD_DEATH_ITEMS.ae(), 0x4B }, OG{ ADD_DEATH_ITEMS.og(), 0x4B }, "own death item" };
		constexpr CallSite DEATH_ROLL{ AE{ ADD_DEATH_ITEM_LIST.ae(), 0xA9 }, OG{ ADD_DEATH_ITEM_LIST.og(), 0xA9 }, "death roll" };
		constexpr CallSite KILL{ AE{ KILL_IMPL.ae(), 0x16F9 }, OG{ KILL_IMPL.og(), 0x12A1 }, "kill" };
		constexpr CallSite BODY_RESET{ AE{ RESET_INVENTORY.ae(), 0x70 }, OG{ RESET_INVENTORY.og(), 0x70 }, "body reset" };

		// AddDeathItemList rolls the TESLeveledList inside the LVLI it got,
		// so the list's form lies this far before it.
		static_assert(sizeof(RE::TESBoundObject) == 0x68);

		using DeathRollNext = Patch::Link<void (*)(RE::TESLeveledList*, std::uint16_t, std::uint16_t, Results::Array*, std::uint32_t, bool,
			RE::INSTANCE_FILTER*, const char*)>;

		HandOverWatch     g_handOver = nullptr;
		OwnDeathItemWatch g_ownDeathItem = nullptr;
		DeathRollWatch    g_deathRoll = nullptr;
		DyingWatch        g_kill = nullptr;
		DyingWatch        g_bodyReset = nullptr;

		HandOver::Next     g_handOverLink;
		OwnDeathItem::Next g_ownDeathItemLink;
		DeathRollNext      g_deathRollLink;
		Dying::Next        g_killLink;
		Dying::Next        g_bodyResetLink;

		// The scopes, each up on the calling thread while vanilla's call of
		// its place runs: the actor whose death items are added and why, and
		// the actor whose own death item list is handed on.
		thread_local RE::Actor* t_dying = nullptr;
		thread_local Death      t_why = Death::kNone;
		thread_local RE::Actor* t_own = nullptr;

		// The vanilla result while the place is not the plugin's or the
		// master switch is off.
		void HandOverHk(RE::TESObjectREFR* a_holder, Results::Array* a_array, std::uint32_t a_list, void* a_outfit)
		{
			if (!g_handOverLink.Live() || !g_handOver || !a_holder || !a_array) {
				return g_handOverLink(a_holder, a_array, a_list, a_outfit);
			}
			HandOver call{ *a_holder, *a_array, a_list, a_outfit, g_handOverLink };
			g_handOver(call);
			if (!call.Ran()) {
				call.Run();
			}
		}

		// The scope goes up even with no Watch, so the death roll knows
		// the actor's own list.
		bool OwnDeathItemHk(RE::TESLevItem* a_list, RE::Actor* a_actor)
		{
			if (!g_ownDeathItemLink.Live() || !a_actor) {
				return g_ownDeathItemLink(a_list, a_actor);
			}
			OwnDeathItem call{ a_list, *a_actor, g_ownDeathItemLink };
			if (g_ownDeathItem) {
				g_ownDeathItem(call);
			}
			return call.Run();
		}

		// Vanilla's roll runs first, so the Watch reads its results.
		void DeathRollHk(RE::TESLeveledList* a_list, std::uint16_t a_level, std::uint16_t a_count, Results::Array* a_array,
			std::uint32_t a_force, bool a_clamp, RE::INSTANCE_FILTER* a_filter, const char* a_name)
		{
			g_deathRollLink(a_list, a_level, a_count, a_array, a_force, a_clamp, a_filter, a_name);
			if (g_deathRollLink.Live() && g_deathRoll && a_list && a_array) {
				g_deathRoll(DeathRoll{ *static_cast<RE::TESLevItem*>(a_list), *a_array });
			}
		}

		template <Death WHY>
		void DyingHk(RE::Actor* a_actor)
		{
			auto&      link = WHY == Death::kKill ? g_killLink : g_bodyResetLink;
			const auto watch = WHY == Death::kKill ? g_kill : g_bodyReset;
			if (!link.Live() || !a_actor) {
				return link(a_actor);
			}
			Dying call{ *a_actor, WHY, link };
			if (watch) {
				watch(call);
			}
			if (!call.Ran()) {
				call.Run();
			}
		}

		template <class Hook>
		bool PatchOne(const CallSite& a_site, const RE::RuntimeID& a_expected, Hook a_hook, Patch::LinkBase& a_link, Part a_part)
		{
			return Patch::PatchCall(a_site, a_expected, reinterpret_cast<std::uintptr_t>(a_hook), a_link, a_part);
		}
	}

	RE::TESBoundObject* Results::Object(std::uint32_t a_at) const
	{
		return a_at < Size() ? _array[a_at].object : nullptr;
	}

	std::int32_t Results::Count(std::uint32_t a_at) const
	{
		return a_at < Size() ? _array[a_at].count : 0;
	}

	bool HandOver::SetCount(std::uint32_t a_at, std::int32_t a_count)
	{
		if (_ran || a_at >= _results.Size()) {
			return false;
		}
		_results._array[a_at].count = std::clamp(a_count, 0, MAX_COUNT);
		return true;
	}

	void HandOver::Run()
	{
		if (!_ran) {
			_ran = true;
			_next(&_holder, &_results._array, _list, _outfit);
		}
	}

	void Dying::Run()
	{
		if (!_ran) {
			_ran = true;
			const Save::Scoped<RE::Actor*> dying{ t_dying, &_actor };
			const Save::Scoped<Death>      why{ t_why, _why };
			_next(&_actor);
		}
	}

	bool OwnDeathItem::Run()
	{
		if (!_ran) {
			_ran = true;
			const Save::Scoped<RE::Actor*> own{ t_own, &_actor };
			_answer = _next(_list, &_actor);
		}
		return _answer;
	}

	RE::Actor* DeathRoll::Actor() const
	{
		return t_own ? t_own : t_dying;
	}

	bool DeathRoll::Own() const
	{
		return t_own != nullptr;
	}

	Death DeathRoll::Why() const
	{
		return t_why;
	}

	bool InstallHandOver(Part a_part, HandOverWatch a_watch)
	{
		g_handOver = a_watch;
		return PatchOne(HAND_OVER, ADD_LEVELED_OBJECTS, &HandOverHk, g_handOverLink, a_part);
	}

	bool InstallOwnDeathItem(Part a_part, OwnDeathItemWatch a_watch)
	{
		g_ownDeathItem = a_watch;
		return PatchOne(OWN_DEATH_ITEM, ADD_DEATH_ITEM_LIST, &OwnDeathItemHk, g_ownDeathItemLink, a_part);
	}

	bool InstallDeathRoll(Part a_part, DeathRollWatch a_watch)
	{
		g_deathRoll = a_watch;
		return PatchOne(DEATH_ROLL, CALCULATE_CURRENT_FORM_LIST, &DeathRollHk, g_deathRollLink, a_part);
	}

	bool InstallKill(Part a_part, DyingWatch a_watch)
	{
		g_kill = a_watch;
		return PatchOne(KILL, ADD_DEATH_ITEMS, &DyingHk<Death::kKill>, g_killLink, a_part);
	}

	bool InstallBodyReset(Part a_part, DyingWatch a_watch)
	{
		g_bodyReset = a_watch;
		return PatchOne(BODY_RESET, ADD_DEATH_ITEMS, &DyingHk<Death::kBodyReset>, g_bodyResetLink, a_part);
	}
}
