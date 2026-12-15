#pragma once

#include "hxef/Parts.h"
#include "hxef/Patch/Link.h"
#include "hxef/Patch/Site.h"
#include "hxef/Settings.h"

#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace hxef
{
	struct Feature;  // Feature.h
}

// Patching the engine's code: a call, or a pointer in a function table. Each
// place is checked first, written when its feature's install ends, built on
// top when another DLL left a plain hook, and left to a mod whose change the
// plugin cannot build on. The plugin writes every place once, at install, and
// never again.
//
// A call is redirected at the 1 call instruction instead of the function it
// points at. A detour rewrites the function's first bytes, so every caller
// lands in the hook. This patches the 1 call that matters and leaves the rest
// alone.
//
// Patch.cpp reads each place, Ledger.cpp keeps and writes them, Sets.cpp says
// whether a set's hooks run, Walk.cpp follows the hooks on a place and judges
// what another DLL left, with Reach.cpp's memory reads, Recheck.cpp reads every
// place back as the game runs, with Changed.cpp's lines and MenuWait.cpp's
// menus, Owners.cpp names who has a place, Losses.cpp finds which pieces are
// off and to whom, see Report.h, and Summary.cpp writes the main log's summary.
namespace hxef::Patch
{
	// Each place belongs to a part, see Parts.h: the open Together's, else the
	// one its patch call names, else its row's. Losing a place of the row's own
	// part in a row with a switch leaves the whole row to the other mod and
	// turns the switch off. A place of any other part goes alone and the rest
	// of the row works. A place from TraceFrom on stays in whatever its row's
	// switch says and never takes anything. In a row with no switch every set
	// stands alone.

	class Together;

	// A set of places that only works whole. Its hooks ask on every call and
	// give the vanilla result while it does not run: before the set is
	// written, when it never is, once a recheck finds one of its places taken,
	// while it waits to see a hook of a changed place run, see Runs, and while
	// the master switch is off.
	class Held
	{
	public:
		Held() = default;

		// False when one of its places was taken as the plugin noted it.
		explicit operator bool() const { return set != 0; }

		// Whether the plugin acts through this set now: the set is the
		// plugin's and the master switch is on, 2 relaxed atomic loads.
		[[nodiscard]] bool Intact() const;

		// Whether the set is still the plugin's, whatever the master switch
		// says. For code that keeps or cleans up what the plugin put in place,
		// never for acting.
		[[nodiscard]] bool Holds() const;

		// Intact, for a hook of the set handing on through a_link. While the
		// set waits it first marks that a_link's hook ran, see Sets.cpp, so
		// it pays the same 2 loads while the set runs.
		[[nodiscard]] bool Runs(const LinkBase& a_link) const;

	private:
		friend class Together;

		explicit Held(std::uint32_t a_set) :
			set(a_set)
		{}

		std::uint32_t set = 0;
	};

	// Each of these notes its place for the row whose turn it is, see Begin,
	// and returns whether the plugin can write it: nobody else was there, or
	// another DLL left a plain hook that the plugin runs on top of. End still
	// leaves it unwritten when another place of its set, or of a switched row's
	// own part, is taken. a_part names a part other than the row's own, see
	// above. A place this game version has none of, or whose expected target
	// it lacks, is noted as off and never read, see Site.h.

	// Points one call at a hook, which hands each call on through a_link. A
	// site can be a jump: a call that is the last thing a function does is
	// often compiled as a jump into the callee, a tail call. Such a site is
	// repointed with a jump, and the hook returns what the callee would have.
	// The expected target is converted to an address only after the site is
	// found, so a missing target never stops the game.
	bool PatchCall(const CallSite& a_site, const RE::RuntimeID& a_expected, std::uintptr_t a_hook, LinkBase& a_link,
		Part a_part = NO_PART);

	// PatchCall for a call through a vtable. The slot stands in for the
	// expected target. While a_link is empty the hook makes the virtual call
	// itself, else it calls a_link, the hook of the DLL the plugin runs on top
	// of.
	bool PatchVirtualCall(const CallSite& a_site, Slot a_slot, std::uintptr_t a_hook, LinkBase& a_link,
		Part a_part = NO_PART);

	// Patches every site in a list that calls a_target, site i with hook i
	// handing on through link i, and logs how many go in, once the row does.
	// On OG a site marked NO_OG_COVERED is skipped and counts as handled.
	std::size_t PatchSites(std::span<const CallSite> a_sites, const RE::RuntimeID& a_target, std::span<const std::uintptr_t> a_hooks,
		std::span<LinkBase* const> a_links, const char* a_what, Part a_part);

	// PatchSites for an array or a span of Links, 1 a site.
	template <class Links>
	std::size_t PatchAll(std::span<const CallSite> a_sites, const RE::RuntimeID& a_target, std::span<const std::uintptr_t> a_hooks,
		Links&& a_links, const char* a_what, Part a_part = NO_PART)
	{
		std::vector<LinkBase*> links;
		for (auto& link : a_links) {
			links.push_back(&link);
		}
		return PatchSites(a_sites, a_target, a_hooks, links, a_what, a_part);
	}

	// One call of a PatchTogether set: site, what it calls, hook and Link.
	// Not named Patch, which would hide this namespace inside it.
	struct Call
	{
		CallSite       site;
		RE::RuntimeID  expected;
		std::uintptr_t hook;
		LinkBase*      link;
	};

	// Patches calls that only work together, all or none: a hook that reads
	// what another hook noted, or 2 results compared with each other.
	Held PatchTogether(std::initializer_list<Call> a_patches, Part a_part = NO_PART);

	// The a_handsOn of a hook that never calls what it found while its set
	// runs. The plugin never runs one on top of another DLL's, which it would
	// skip.
	inline constexpr bool NEVER_HANDS_ON = false;

	// Points a pointer the game calls through at a hook: a function table slot
	// or a console command's function. It must be empty, lead into Fallout4.exe
	// or hold a plain hook of another DLL, which the hook hands on to. Returns
	// the original the hook calls, 0 for an empty place, or nothing where the
	// plugin cannot write it, see above. a_link is filled the same way.
	std::optional<std::uintptr_t> PatchPointer(std::uintptr_t a_where, std::uintptr_t a_hook, const char* a_what,
		Part a_part = NO_PART, bool a_handsOn = true, LinkBase* a_link = nullptr);

	// PatchPointer for a slot of the function table a_table names. a_link is
	// filled so the hook can ask its set, see LinkBase::Live, though the hook
	// hands on through the pointer this returns, not through it.
	std::optional<std::uintptr_t> PatchTableSlot(const RE::RuntimeID& a_table, Slot a_slot, std::uintptr_t a_hook,
		const char* a_what, Part a_part, bool a_handsOn, LinkBase* a_link);

	template <class F>
	std::optional<std::uintptr_t> PatchSlot(const RE::RuntimeID& a_table, Slot a_slot, F a_hook, const char* a_what,
		Part a_part = NO_PART, bool a_handsOn = true, LinkBase* a_link = nullptr)
	{
		return PatchTableSlot(a_table, a_slot, REX::UNRESTRICTED_CAST<std::uintptr_t>(a_hook), a_what, a_part, a_handsOn, a_link);
	}

	// The a_everyCall of a Together whose hooks must run on every call, so any
	// change of one of its places after install turns it off for good.
	inline constexpr bool EVERY_CALL = true;

	// The a_waits of a Together whose hooks may run while only some of its
	// places do, such as one that only feeds the bug report logs. A recheck
	// that finds a place changed then leaves the set running as long as the
	// call still reaches the plugin, as for a place alone, instead of making
	// it wait until the hook of every changed place has run again.
	inline constexpr bool NO_WAIT = false;

	// Every place noted while one lives goes in whole or not at all, belongs
	// to a_part and shares one Held. One opened inside another joins it.
	class Together
	{
	public:
		explicit Together(Part a_part = NO_PART, bool a_everyCall = false, bool a_waits = true);
		~Together();
		Together(const Together&) = delete;
		Together& operator=(const Together&) = delete;

		[[nodiscard]] Held Set() const;

	private:
		std::uint32_t set;
	};

	// Run's Install walk. Begin opens a row's turn, End writes what the row
	// noted by the rule in Ledger.cpp, and a place noted outside a turn is left
	// alone. SayOnTop logs each place the plugin runs on top of once every row
	// is in, since a later row can leave its pieces off.
	void Begin(const Feature& a_row);
	void End();
	void SayOnTop();

	// A DLL found on a place: one the plugin left the place to, one it runs on
	// top of, or one hooked over it. dll is a file name or empty. sure says it
	// is a mod: the plugin supports the game, or the place leads outside
	// Fallout4.exe, or it changed since the plugin wrote it or found it taken.
	// Not sure means the game version, which the plugin does not support or
	// which has no such place. IsMod says whether a line names it.
	struct Owner
	{
		std::string dll;
		bool        sure = false;

		[[nodiscard]] bool IsMod() const { return sure || !dll.empty(); }
		bool               operator==(const Owner&) const = default;
	};

	// The order owners are listed in: named DLLs by name, then another mod,
	// then this game version.
	[[nodiscard]] bool Before(const Owner& a_lhs, const Owner& a_rhs);

	// The owners as a list to print: each named DLL, then a_unnamed once for
	// any owner the plugin cannot name. Empty when every owner is this game
	// version.
	[[nodiscard]] std::vector<std::string> OwnerNames(std::span<const Owner> a_owners, std::string_view a_unnamed);

	// Owners in a log line: "A.dll and B.dll", "another mod", or "this game
	// version (1.11.191), which is not supported" when every one is that, on
	// OG "this game version (1.10.163)".
	[[nodiscard]] std::string Words(std::span<const Owner> a_owners);

	// Whether a switch or stepper is left to another mod, false for any other
	// setting. Asked by the walks and the MCM page, never by a hot hook.
	[[nodiscard]] bool IsYielded(const Settings::Named& a_setting);

	// Reads back every place the plugin noted, written or left alone, and
	// follows the hooks of any DLL that changed one since. While the call still
	// reaches the plugin the place is shared, except in a set that has to run
	// on every call, see EVERY_CALL. Else the plugin's change there is off from
	// now on, or at a place of WaitPlaces once its menu opens with no call
	// reaching the plugin. a_moment says when, for the log. True when the
	// Summary changes or a wait ends in a cut.
	bool Recheck(std::string_view a_moment);

	// -------------------------------------------------------------------
	// The places a recheck lets wait for their menu
	// -------------------------------------------------------------------

	// A menu whose opens and closes a recheck counts: its name as the game
	// names it, such as RE::BarterMenu::MENU_NAME, and as the log names it,
	// "barter screen".
	struct WaitMenu
	{
		std::string_view name;
		std::string_view words;
	};

	// A place every open of its menu calls, by the name its row patched it
	// with, and its menu's place in WaitMenus. A recheck makes such a place
	// wait for its menu instead of cutting it. The first call that reaches the
	// plugin's hook brings it back, and once the menu opens and closes with
	// none the place is cut. Its hook asks its Link's Runs, see Link.h. A
	// place here must have pieces that need nothing a wait can hold off, or its
	// wait would read as a cut.
	struct WaitPlace
	{
		std::string_view what;
		std::size_t      menu;
	};

	// Defined by the plugin, optional. Either may be empty, and both are empty
	// for a plugin with no such place. At most 8 menus.
	[[nodiscard]] std::span<const WaitMenu>  WaitMenus();
	[[nodiscard]] std::span<const WaitPlace> WaitPlaces();
}

// What is left to other mods and why, for the MCM page and the main log.
#include "hxef/Patch/Report.h"
