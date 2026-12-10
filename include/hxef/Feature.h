#pragma once

#include "hxef/Plugin.h"

#include "hxef/Parts.h"
#include "hxef/Patch/Patch.h"
#include "hxef/Settings.h"

#include <cstddef>
#include <span>
#include <string_view>

namespace hxef
{
	// One feature and the 4 points where the library calls it. Any may be left
	// out.
	//
	// The plugin's Features lists every feature in the order it runs. Run
	// walks the list forward for Install and Load and backward for Unload, and
	// Movies walks it for OnMovieLoaded. Every walk calls every row whatever its
	// switch says. Only a row whose switch is left to another mod is skipped, by
	// Install and OnMovieLoaded, see Runs. A new feature is a namespace with
	// these entry points and 1 row in the plugin's Features.
	struct Feature
	{
		const char* name = nullptr;

		// The switch or stepper this feature's hooks ask on every call, or
		// nothing for one always on. While it is off the hooks give the vanilla
		// result.
		Settings::Gate on{};

		// The part this row's places belong to unless a patch call names
		// another, see Patch/Patch.h. Of the rows on 1 switch, only the 1 with a
		// part names the part the switch stands for, see PartOf. Every row that
		// patches has one.
		Part part = NO_PART;

		// The part this row's switch rides on. When another mod takes a place of
		// it, this row's switch goes off with it, see Lose in Ledger.cpp.
		Part needs = NO_PART;

		// Patches code, once, after every plugin has loaded and before any game
		// thread runs. No game data exists yet, but what the executable holds is
		// there from the start, such as its function tables and its console
		// commands.
		void (*Install)() = nullptr;

		// Reads the load order, every time game data has loaded: at the start and
		// after every full reset.
		void (*Load)() = nullptr;

		// Releases every form Load kept, just before the game deletes them all.
		void (*Unload)() = nullptr;

		// Adds to a menu movie. Runs for every movie the game loads and checks the
		// file name itself, see Movies::IsMovie.
		void (*OnMovieLoaded)(Scaleform::GFx::Movie& a_movie, std::string_view a_file) = nullptr;

		// False once the part its switch stands for is left to another mod, or
		// the part it rides on. Such a row is not installed and adds nothing to a
		// movie. Load and Unload run for it anyway.
		[[nodiscard]] bool Runs() const { return !on || !Patch::IsYielded(*on.Setting()); }
	};

	// Defined by the plugin. Every feature, in the order they run.
	[[nodiscard]] std::span<const Feature> Features();

	// Checks on the plugin's table, each for a static_assert beside it.

	// Whether every row that patches has a part of its own, so a place that
	// names no part has one, and a part's loss reads the same wherever it is
	// asked. A part from TraceFrom on counts, as for Box::Install.
	[[nodiscard]] consteval bool RowsHaveParts(std::span<const Feature> a_rows)
	{
		for (std::size_t i = 0; i < a_rows.size(); i++) {
			const auto part = a_rows[i].part;
			if (a_rows[i].Install && part == NO_PART) {
				return false;
			}
			for (std::size_t j = 0; j < i; j++) {
				if (part != NO_PART && a_rows[j].part == part) {
					return false;
				}
			}
		}
		return true;
	}

	// Whether every needs is the part of a row above it, so its places are
	// settled before the turn of the row that rides on it.
	[[nodiscard]] consteval bool NeedsRowsAbove(std::span<const Feature> a_rows)
	{
		for (std::size_t i = 0; i < a_rows.size(); i++) {
			if (a_rows[i].needs == NO_PART) {
				continue;
			}
			bool found = false;
			for (std::size_t j = 0; j < i; j++) {
				found = found || a_rows[j].part == a_rows[i].needs;
			}
			if (!found) {
				return false;
			}
		}
		return true;
	}

	// Whether, of the rows on 1 switch or stepper, exactly 1 has a part, the
	// one PartOf gives.
	[[nodiscard]] consteval bool SwitchesNamed(std::span<const Feature> a_rows)
	{
		for (const auto& row : a_rows) {
			if (!row.on) {
				continue;
			}
			std::size_t named = 0;
			for (const auto& other : a_rows) {
				if (other.on.Setting() == row.on.Setting() && other.part != NO_PART) {
					named++;
				}
			}
			if (named != 1) {
				return false;
			}
		}
		return true;
	}

	// The part a switch stands for: the part of the 1 row with that switch and
	// a part. NO_PART for any other setting.
	[[nodiscard]] Part PartOf(const Settings::Named& a_switch);

	// The row of that name with a part, in any case as for Settings::IsIdOf, as
	// a script names a feature, or nullptr.
	[[nodiscard]] const Feature* FeatureNamed(std::string_view a_name);
}
