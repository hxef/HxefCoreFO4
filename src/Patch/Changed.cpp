#include "Patch/Changed.h"
#include "Patch/MenuWait.h"

#include "hxef/Feature.h"

#include <algorithm>
#include <format>
#include <span>
#include <string>
#include <string_view>

// The main log lines a place another DLL changed gets, and the DLL each one
// names. They run under the ledger's lock, as Recheck.cpp calls them.
namespace hxef::Patch
{
	namespace
	{
		// The sentence that says the plugin could not read the walk, see
		// CutLine.
		std::string CannotRead(const Place& a_place, const Walked& a_walked)
		{
			const auto cutter = Cutter(a_place, a_walked);
			return std::format(" {0:s} cannot read where {1:s}'s hook leads, so it cannot tell whether the call still reaches {0:s}.",
				Name(), Words(std::span{ &cutter, 1 }));
		}
	}

	std::string Newest(const Place& a_place)
	{
		return Words(std::span{ &a_place.owners.back(), 1 });
	}

	std::string By(const Place& a_place)
	{
		const auto* wait = WaitingOf(a_place);
		const auto& line = wait ? wait->line : a_place.line;
		if (!line.empty()) {
			return Over(line);
		}
		if (!a_place.owners.empty()) {
			return Newest(a_place);
		}
		const auto owner = OwnerAt(a_place.where, a_place.kind, true);
		return Words(std::span{ &owner, 1 });
	}

	bool AddOwner(Place& a_place, const Owner& a_owner)
	{
		if (std::ranges::find(a_place.owners, a_owner) != a_place.owners.end()) {
			return false;
		}
		a_place.owners.push_back(a_owner);
		return true;
	}

	Owner Cutter(const Place& a_place, const Walked& a_walked)
	{
		return a_walked.dlls.empty() ? OwnerAt(a_place.where, a_place.kind, true) : a_walked.dlls.back();
	}

	std::string Tail(const Place& a_place)
	{
		const auto trace = TraceTail(a_place);
		return trace.empty() ? std::format(" {:s} still counts it as left to another mod while the game runs.", Name()) : std::string{ trace };
	}

	bool SwitchLeft(const Place& a_place)
	{
		return a_place.use != Use::kTraceOnly && a_place.row->on && YieldedLocked(a_place.row->on.Setting());
	}

	std::string ChangedLine(const Place& a_place, std::string_view a_tail, std::string_view a_trace)
	{
		return std::format("{:s}: {:s} at {:X} was changed by {:s} after {:s} patched it.{:s}{:s}", NameOf(a_place), a_place.what,
			a_place.where, By(a_place), Name(), a_tail, a_trace);
	}

	std::string CutLine(const Place& a_place, bool a_everyCall, const Walked& a_walked)
	{
		std::string tail;
		if (!a_everyCall && a_walked.reaches == Reaches::kUnread) {
			tail = CannotRead(a_place, a_walked);
		}
		if (const auto* row = RowOfPart(a_place.part); row && !row->cut.empty()) {
			const auto off = PiecesOffTail(a_place);
			tail += off.empty() ? row->cut : std::string_view{ off };
		} else {
			tail += a_place.use == Use::kTraceOnly ? std::string{ " It only fed the bug report logs, so play is not affected."sv } :
			        a_everyCall                    ? std::format(" {:s}'s change there has to run on every call, so it is off from now on.", Name()) :
			                                         std::format(" {:s}'s change there is off from now on.", Name());
		}
		return ChangedLine(a_place, tail);
	}

	std::string LoopLine(const Place& a_place, const Owner& a_dll)
	{
		const auto dll = Words(std::span{ &a_dll, 1 });
		return std::format("{0:s}: {1:s} hooked {2:s} at {3:X} both before and after {4:s}, so its hook and {4:s}'s hand each call back and forth without end. The game will most likely crash the next time it is used, and removing {1:s} stops that.",
			NameOf(a_place), dll, a_place.what, a_place.where, Name());
	}

	// A waiting place keeps only the DLL that cuts the plugin off in its line,
	// see MenuWait.
	std::string WaitTail(const Place& a_place)
	{
		const auto* wait = WaitingOf(a_place);
		if (!wait) {
			return std::format(" If the call still reaches {0:s}, {0:s}'s change there comes back the next time it is used.", Name());
		}
		const auto doubt = wait->unread ? CannotRead(a_place, { .dlls = a_place.line }) : std::string{};
		return std::format("{0:s} {1:s}'s change there comes back if the call reaches {1:s} the next time the {2:s} opens, and stays off for good if it does not.",
			doubt, Name(), MenuWords(*wait));
	}

	std::string VerdictLine(const Place& a_place, const MenuWait& a_wait)
	{
		const auto tail = std::format(" The {0:s} opened and the call did not reach {1:s}, so {1:s}'s change there is off from now on.", MenuWords(a_wait), Name());
		return ChangedLine(a_place, tail);
	}
}
