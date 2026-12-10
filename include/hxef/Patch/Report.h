#pragma once

#include "hxef/Parts.h"
#include "hxef/Patch/Patch.h"
#include "hxef/Settings.h"

#include <optional>
#include <string>
#include <vector>

// Which pieces of each part are off and why, see Parts.h, as the MCM page's
// grey lines and the main log's summary say it. Losses.cpp and Summary.cpp.
// Included by Patch.h.
namespace hxef::Patch
{
	// Why pieces of a part are off: the part whose places were taken, the part
	// itself or the part of a piece they need, as a switch goes off with a
	// part it rides on, and that part's pieces it lost.
	struct Cause
	{
		Part               part = NO_PART;
		std::vector<Piece> pieces;  // the shown pieces of the lost part off for this cause
		std::vector<Piece> taken;
		std::vector<Owner> owners;  // each once, in the order of Before
		bool               waits = false;  // off only while its set waits, see Sets.cpp
	};

	// A part another mod took some of: 1 cause, or 1 for each where its pieces
	// went to 2 mods or off for 2 reasons, and its shown pieces still working.
	struct Loss
	{
		Part               part = NO_PART;
		std::vector<Cause> causes;
		std::vector<Piece> works;
	};

	// The part's loss, nothing while all of it is the plugin's. A trace only
	// place never counts, nor a piece off only as the switch it rides on is
	// left to another mod. Each takes the lock, so no hook asks one every hit
	// or frame.
	[[nodiscard]] std::optional<Loss> LossOf(Part a_part);

	// Every part another mod took some of, in the plugin's Features order.
	[[nodiscard]] std::vector<Loss> Losses();

	// The loss that turned a switch or stepper off, nothing while it is free
	// or for any other setting.
	[[nodiscard]] std::optional<Loss> YieldOf(const Settings::Named& a_setting);

	// What a setting still does, see SettingLink in Parts.h: its core and side
	// pieces off, its core pieces working and the one no mod can take.
	struct Effect
	{
		std::vector<Piece> off;
		std::vector<Piece> works;
		bool               idle = false;  // the player has its switch, or the one it sits under, off, so it gets no line or mark
		[[nodiscard]] bool None() const { return !off.empty() && works.empty(); }
	};

	[[nodiscard]] Effect EffectOf(const Settings::Named& a_setting);

	// The log line of a switch or stepper left to another mod, "Story
	// autosaves: off, left to SomeMod.dll.", empty while free.
	[[nodiscard]] std::string OffLine(const Settings::Named& a_setting);

	// The main log's line of every part whose own places another mod took:
	// "Left to other mods: Manual and quick saves (quicksave key,
	// SomeMod.dll), Autosaves (SomeMod.dll).", then the
	// parts only this game version keeps off, "Off on game version 1.11.191,
	// which is not supported: Fast travel." or on OG "Off on game
	// version 1.10.163: Fast travel." Empty when there are none.
	[[nodiscard]] std::string LeftLine();

	// The main log's line of every part the plugin shares a place of with
	// another DLL, which still works: "Shared with other mods: Fast travel
	// (SomeMod.dll)." Empty while the plugin shares nothing.
	[[nodiscard]] std::string SharedLine();

	// The main log's summary as it reads now, its Left, Shared and setting
	// lines that say something. KeepSummary keeps it as the last one written,
	// true when it reads differently from the one kept before.
	[[nodiscard]] std::vector<std::string> Summary();
	bool                                   KeepSummary(const std::vector<std::string>& a_summary);
}
