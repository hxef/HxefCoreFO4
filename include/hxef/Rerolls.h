#pragma once

#include "hxef/Parts.h"
#include "hxef/Patch/Patch.h"

#include <RE/Fallout.h>

#include <cstdint>

// The attach pass: vanilla picks a world item's base again from the leveled
// list that placed it, TESObjectREFR::RerollLeveledItemBase, on 4 roads. It
// returns at once for an item no leveled list placed, a plain placed gun for
// one. The library patches every call of it on 1.11.240 and on OG, and the
// first of its 2 calls to ExtraDataList::RemoveByType, the one that clears the
// old mods, which runs once on every real reroll and never without one. So
// the plugin hears each call with its road and whether vanilla really rolled.
//
// The plugin calls Install from its Install, once:
//
//   void Watch(hxef::Rerolls::Reroll& a_call)
//   {
//       const auto before = Read(a_call.Ref());
//       if (a_call.Run()) { ... }
//   }
//   const auto rerolls = hxef::Rerolls::Install(Part::kWorld, Watch, WORDS);
namespace hxef::Rerolls
{
	// Why vanilla picks a world item again.
	enum class Road : std::uint8_t
	{
		kFirstAttach,  // a cell attaching for the first time, so every item there is new
		kRespawn,      // a reference whose respawn time ran out, put back where the editor placed it
		kReset,        // a cell resetting what nobody changed, only a real reroll counts
		kEnable,       // a reference enabled, only a real reroll counts
	};

	// 1 call of the reroll on 1 reference, as the plugin's Watch gets it.
	// The library runs vanilla's call after Watch when Watch did not.
	class Reroll
	{
	public:
		using Next = Patch::Link<void (*)(RE::TESObjectREFR*)>;

		Reroll(RE::TESObjectREFR& a_ref, Road a_road, const Next& a_next) :
			_ref(a_ref),
			_next(a_next),
			_road(a_road)
		{}

		[[nodiscard]] RE::TESObjectREFR& Ref() const { return _ref; }
		[[nodiscard]] Road               Way() const { return _road; }

		// Runs vanilla's call, or that of the DLL under the plugin, once. Each
		// later call only answers again. True when vanilla really picked the
		// item again.
		bool Run();

		[[nodiscard]] bool Ran() const { return _ran; }

	private:
		RE::TESObjectREFR& _ref;
		const Next&        _next;
		Road               _road;
		bool               _ran = false;
		bool               _rolled = false;
	};

	// The plugin's work around 1 call, on the thread that attaches, resets
	// or enables. It reads what it needs, calls Run and acts on its answer.
	// It hears every call while the set runs and the master switch is on, a
	// save being applied too, so it asks hxef::Save itself.
	using Watch = void (*)(Reroll& a_call);

	// The plugin's words for what each place's loss costs, as the main log
	// names a place it leaves to another mod: the calls of the reroll, the
	// call that tells a real reroll, and OG's call at a cell's first attach.
	struct Words
	{
		const char* rerolls;
		const char* rolled;
		const char* firstAttach;
	};

	// Patches the places in 1 set that works whole, under a_part, during the
	// plugin's Install, see Patch.h. a_watch hears each call. The set, false
	// when one of its places was taken. A part from TraceFrom on takes nothing
	// from play, so its set is a NO_WAIT one: it keeps running when another
	// DLL builds on top of a place later and still hands the call on.
	[[nodiscard]] Patch::Held Install(Part a_part, Watch a_watch, const Words& a_words);
}
