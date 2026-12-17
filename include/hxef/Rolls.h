#pragma once

#include "hxef/Parts.h"
#include "hxef/Patch/Patch.h"

#include <RE/Fallout.h>

#include <cstdint>

// Where vanilla rolls a leveled list into an inventory, and the death around
// such a roll, on 1.11.240 and on OG. 5 places, each a call the library
// patches alone, so a place that is missing or changed turns only itself off
// with 1 line in the main log:
//
// - the hand over: TESObjectREFR::InitStartingInventory hands a holder's
//   rolled leveled line to AddLeveledObjectsToInventory, which adds it. A
//   container's or an actor's own line, never its outfit.
// - the own death item: Actor::AddDeathItems hands the actor's own death item
//   list to Actor::AddDeathItemList. A quest alias's death items reach that
//   function from DeathItemAdder instead, which no place here hears.
// - the death roll: AddDeathItemList rolls the list it got, the actor's own
//   or an alias's, and then adds the results.
// - the kill: Actor::KillImpl calls AddDeathItems for an NPC that dies in
//   play, before it drops its equipped weapon. KillImpl skips the call for an
//   actor that dies again after a reanimation.
// - the body reset: Actor::ResetInventory calls AddDeathItems for a body,
//   such as an NPC placed dead.
//
// Each place takes its own Watch, which may be null: the place then only
// raises its thread scope. The kill, the body reset and the own death item
// raise a scope on the calling thread while vanilla's call runs, so the death
// roll inside knows its actor, whether it is that actor's own list, and why
// the actor's death items are added. Every Watch runs on the thread that
// rolls, most often a job thread and at times the main thread, also while a
// save is being applied, so it asks hxef::Save itself.
//
// The plugin calls each Install it needs from its Install, once:
//
//   void Watch(hxef::Rolls::HandOver& a_call)
//   {
//       for (std::uint32_t i = 0; i < a_call.Rolled().Size(); i++) { ... a_call.SetCount(i, n); }
//   }
//   hxef::Rolls::InstallHandOver(Part::kRolls, Watch);
namespace hxef::Rolls
{
	// The results of 1 roll as vanilla's roll left them, 1 entry per object
	// with its count. The array's size is vanilla's alone: no call here
	// changes it, so every entry vanilla cleans up stays inside it.
	class Results
	{
	public:
		using Array = RE::BSScrapArray<RE::CALCED_OBJECT>;

		explicit Results(Array& a_array) :
			_array(a_array)
		{}

		[[nodiscard]] std::uint32_t Size() const { return _array.size(); }

		// Entry a_at's object and count, nothing and 0 past the size.
		[[nodiscard]] RE::TESBoundObject* Object(std::uint32_t a_at) const;
		[[nodiscard]] std::int32_t        Count(std::uint32_t a_at) const;

	private:
		friend class HandOver;

		Array& _array;
	};

	// The highest count a result takes, the count vanilla asks of a leveled
	// line being 16 bits.
	inline constexpr std::int32_t MAX_COUNT = 65535;

	// 1 call of the hand over, as the plugin's Watch gets it, before vanilla
	// adds anything. The library runs vanilla's call after the Watch when the
	// Watch did not.
	class HandOver
	{
	public:
		using Next = Patch::Link<void (*)(RE::TESObjectREFR*, Results::Array*, std::uint32_t, void*)>;

		HandOver(RE::TESObjectREFR& a_holder, Results::Array& a_array, std::uint32_t a_list, void* a_outfit, const Next& a_next) :
			_holder(a_holder),
			_results(a_array),
			_next(a_next),
			_outfit(a_outfit),
			_list(a_list)
		{}

		// The container or the actor whose line was rolled.
		[[nodiscard]] RE::TESObjectREFR& Holder() const { return _holder; }

		// The form ID of the leveled list vanilla rolled, as it hands it on.
		[[nodiscard]] std::uint32_t ListId() const { return _list; }

		[[nodiscard]] const Results& Rolled() const { return _results; }

		// Sets entry a_at's count before vanilla adds it, held to 0 to
		// MAX_COUNT. At 0 vanilla adds nothing of it, and the entry stays in
		// the array. False past the size or once vanilla's call ran.
		bool SetCount(std::uint32_t a_at, std::int32_t a_count);

		// Runs vanilla's call, or that of the DLL under the plugin, once.
		void Run();

		[[nodiscard]] bool Ran() const { return _ran; }

	private:
		RE::TESObjectREFR& _holder;
		Results            _results;
		const Next&        _next;
		void*              _outfit;  // handed on as vanilla gave it, empty at this call
		std::uint32_t      _list;
		bool               _ran = false;
	};

	// Why an actor's death items are added: the place whose scope is up on
	// this thread.
	enum class Death : std::uint8_t
	{
		kNone,       // neither the kill nor the body reset is up, or neither is installed
		kKill,       // an NPC that dies in play, inside KillImpl
		kBodyReset,  // a body's inventory reset, inside Actor::ResetInventory
	};

	// 1 call of AddDeathItems from the kill or the body reset, as the
	// plugin's Watch gets it. The actor's inventory is as it was before its
	// death items: the stock it carries, its equipped gear still on it at a
	// kill. Run raises the scope and runs vanilla's call. The library runs it
	// after the Watch when the Watch did not.
	class Dying
	{
	public:
		using Next = Patch::Link<void (*)(RE::Actor*)>;

		Dying(RE::Actor& a_actor, Death a_why, const Next& a_next) :
			_actor(a_actor),
			_next(a_next),
			_why(a_why)
		{}

		[[nodiscard]] RE::Actor& Actor() const { return _actor; }
		[[nodiscard]] Death      Why() const { return _why; }

		// Runs vanilla's call, or that of the DLL under the plugin, once, with
		// this place's scope up.
		void Run();

		[[nodiscard]] bool Ran() const { return _ran; }

	private:
		RE::Actor&  _actor;
		const Next& _next;
		Death       _why;
		bool        _ran = false;
	};

	// 1 call of AddDeathItemList with the actor's own death item list, as the
	// plugin's Watch gets it. Run raises the scope and runs vanilla's call.
	// The library runs it after the Watch when the Watch did not.
	class OwnDeathItem
	{
	public:
		using Next = Patch::Link<bool (*)(RE::TESLevItem*, RE::Actor*)>;

		OwnDeathItem(RE::TESLevItem* a_list, RE::Actor& a_actor, const Next& a_next) :
			_list(a_list),
			_actor(a_actor),
			_next(a_next)
		{}

		[[nodiscard]] RE::Actor& Actor() const { return _actor; }

		// The actor's own death item list, nothing for an actor with none.
		[[nodiscard]] RE::TESLevItem* List() const { return _list; }

		// Runs vanilla's call, or that of the DLL under the plugin, once, with
		// this place's scope up. Vanilla's answer, which AddDeathItems hands
		// on, every later call only answers again.
		bool Run();

		[[nodiscard]] bool Ran() const { return _ran; }

	private:
		RE::TESLevItem* _list;
		RE::Actor&      _actor;
		const Next&     _next;
		bool            _ran = false;
		bool            _answer = false;
	};

	// 1 death roll, right after vanilla's roll and before AddDeathItemList
	// adds the results. The plugin only reads it. Whether that add takes a
	// count of 0 safely is not known yet, so no count can be changed here.
	class DeathRoll
	{
	public:
		DeathRoll(RE::TESLevItem& a_list, Results::Array& a_array) :
			_list(a_list),
			_results(a_array)
		{}

		// The list rolled, the actor's own death item or a quest alias's.
		[[nodiscard]] RE::TESLevItem& List() const { return _list; }

		[[nodiscard]] const Results& Rolled() const { return _results; }

		// The actor the scopes on this thread name: the own death item's, else
		// the kill's or the body reset's, nothing when none is up.
		[[nodiscard]] RE::Actor* Actor() const;

		// Whether the list is the actor's own death item, so the own death
		// item's scope is up. False for an alias's list, and when that place
		// is not installed.
		[[nodiscard]] bool Own() const;

		// Why the death items are added, by the scope up on this thread.
		[[nodiscard]] Death Why() const;

	private:
		RE::TESLevItem& _list;
		Results         _results;
	};

	// The plugin's work at each place, on the thread that calls it.
	using HandOverWatch = void (*)(HandOver& a_call);
	using DyingWatch = void (*)(Dying& a_call);
	using OwnDeathItemWatch = void (*)(OwnDeathItem& a_call);
	using DeathRollWatch = void (*)(const DeathRoll& a_roll);

	// Each patches its 1 place alone, under a_part, during the plugin's
	// Install, see Patch.h. a_watch hears each call while the place is the
	// plugin's and the master switch is on, and may be null. The main log
	// and PiecesAt name the places "hand over", "own death item", "death
	// roll", "kill" and "body reset". True when the place can be written. A
	// place this game lacks, or whose call is not the one expected, logs 1
	// line and stays vanilla's, and so does every other place's work that
	// rests on its scope.
	bool InstallHandOver(Part a_part, HandOverWatch a_watch);
	bool InstallOwnDeathItem(Part a_part, OwnDeathItemWatch a_watch);
	bool InstallDeathRoll(Part a_part, DeathRollWatch a_watch);
	bool InstallKill(Part a_part, DyingWatch a_watch);
	bool InstallBodyReset(Part a_part, DyingWatch a_watch);
}
