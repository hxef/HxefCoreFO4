#include "hxef/Rerolls.h"

#include "hxef/Runtime.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <iterator>

// The reroll's places and their hooks, declared in Rerolls.h.
namespace hxef::Rerolls
{
	namespace
	{
		using Patch::AE;
		using Patch::CallSite;
		using Patch::OG;

		// The calls to TESObjectREFR::RerollLeveledItemBase, 1 a road. OG has
		// no first attach reroll call. A cell attaching there for the first
		// time calls ResetUnchangedRefInventory, which 1.11.240 has inline
		// here, and its reroll is the unchanged reroll site. So
		// FIRST_ATTACH_SITE stands in for this site there.
		constexpr CallSite REROLL_SITES[] = {
			{ AE{ 2200352, 0x828 }, Patch::NO_OG_COVERED, "first attach reroll" },
			{ AE{ 2200352, 0x638 }, OG{ 1080467, 0x5DD }, "respawn reroll" },
			{ AE{ RE::ID::TESObjectREFR::ResetUnchangedRefInventory.ae(), 0x03C, true }, OG{ RE::ID::TESObjectREFR::ResetUnchangedRefInventory.og(), 0x03C, true }, "unchanged reroll" },
			{ AE{ RE::ID::TESObjectREFR::Enable.ae(), 0x1DB }, OG{ RE::ID::TESObjectREFR::Enable.og(), 0x1F7 }, "enable reroll" },
		};
		constexpr Road ROADS[] = { Road::kFirstAttach, Road::kRespawn, Road::kReset, Road::kEnable };
		static_assert(std::size(ROADS) == std::size(REROLL_SITES));

		// The first of the reroll's 2 calls to ExtraDataList::RemoveByType,
		// the one that clears the old mods.
		constexpr CallSite REROLL_MODS_SITE[] = {
			{ AE{ RE::ID::TESObjectREFR::RerollLeveledItemBase.ae(), 0x157 }, OG{ RE::ID::TESObjectREFR::RerollLeveledItemBase.og(), 0x159 }, "reroll mods" },
		};

		// OG's call to ResetUnchangedRefInventory at a cell's first attach.
		constexpr CallSite FIRST_ATTACH_SITE[] = {
			{ Patch::NO_AE, OG{ 1080467, 0x79E }, "first attach" },
		};

		Watch g_watch = nullptr;

		std::array<Reroll::Next, std::size(REROLL_SITES)>                                g_rerollLinks;
		std::array<Patch::Link<bool (*)(RE::ExtraDataList*, std::uint8_t)>, 1>           g_modsLink;
		std::array<Patch::Link<void (*)(void*, RE::TESObjectREFR*, std::uint64_t)>, 1> g_firstAttachLink;
		Patch::Held                                                                      g_rerolls;

		// Up while vanilla's reroll runs inside Reroll::Run, and while OG's
		// first attach call runs, so the unchanged reroll site inside it
		// takes the first attach road.
		thread_local bool t_rerolled = false;
		thread_local bool t_firstAttach = false;

		// a_flag set to a_value for a scope, and put back after.
		class Scoped
		{
		public:
			Scoped(bool& a_flag, bool a_value) :
				_flag(a_flag),
				_before(a_flag)
			{
				_flag = a_value;
			}
			~Scoped() { _flag = _before; }
			Scoped(const Scoped&) = delete;
			Scoped& operator=(const Scoped&) = delete;

		private:
			bool& _flag;
			bool  _before;
		};

		// The type goes as a byte. The engine sets only the low byte, so a
		// 4 byte enum here would read 3 bytes of junk.
		bool RerollModsHk(RE::ExtraDataList* a_extra, std::uint8_t a_type)
		{
			if (g_rerolls.Runs(g_modsLink[0])) {
				t_rerolled = true;
			}
			return g_modsLink[0](a_extra, a_type);
		}

		// The 1st and 3rd arguments pass on as the game gave them. Runs is
		// asked only so a set waiting on this place can end.
		void FirstAttachHk(void* a_data, RE::TESObjectREFR* a_ref, std::uint64_t a_arg)
		{
			static_cast<void>(g_rerolls.Runs(g_firstAttachLink[0]));
			const Scoped first{ t_firstAttach, true };
			g_firstAttachLink[0](a_data, a_ref, a_arg);
		}

		// The vanilla result while the set does not run.
		template <std::size_t I>
		void RerollHk(RE::TESObjectREFR* a_ref)
		{
			if (!g_rerolls.Runs(g_rerollLinks[I]) || !a_ref || !g_watch) {
				return g_rerollLinks[I](a_ref);
			}
			const auto road = ROADS[I] == Road::kReset && t_firstAttach ? Road::kFirstAttach : ROADS[I];
			Reroll call{ *a_ref, road, g_rerollLinks[I] };
			g_watch(call);
			if (!call.Ran()) {
				call.Run();
			}
		}
	}

	bool Reroll::Run()
	{
		if (!_ran) {
			_ran = true;
			const Scoped watch{ t_rerolled, false };
			_next(&_ref);
			_rolled = t_rerolled;
		}
		return _rolled;
	}

	Patch::Held Install(Part a_part, Watch a_watch, const Words& a_words)
	{
		g_watch = a_watch;
		// A Watch on a part from TraceFrom on takes nothing from play, so its
		// set keeps running beside a DLL that builds on top of a place. Held
		// whole, it waited for the hook of every changed place, and the
		// respawn and enable roads can stay unused for a whole session.
		const Patch::Together rerolls{ a_part, false, a_part < TraceFrom() };
		const auto            hooks = Patch::PerSite<std::size(REROLL_SITES)>([]<std::size_t I>() { return &RerollHk<I>; });
		Patch::PatchAll(REROLL_SITES, RE::ID::TESObjectREFR::RerollLeveledItemBase, hooks, g_rerollLinks, a_words.rerolls);
		const auto modsHooks = Patch::PerSite<std::size(REROLL_MODS_SITE)>([]<std::size_t I>() { return &RerollModsHk; });
		Patch::PatchAll(REROLL_MODS_SITE, RE::ID::ExtraDataList::RemoveByType, modsHooks, g_modsLink, a_words.rolled);
		if (Runtime::OldGen()) {
			const auto firstHooks = Patch::PerSite<std::size(FIRST_ATTACH_SITE)>([]<std::size_t I>() { return &FirstAttachHk; });
			Patch::PatchAll(FIRST_ATTACH_SITE, RE::ID::TESObjectREFR::ResetUnchangedRefInventory, firstHooks, g_firstAttachLink, a_words.firstAttach);
		}
		g_rerolls = rerolls.Set();
		return g_rerolls;
	}
}
