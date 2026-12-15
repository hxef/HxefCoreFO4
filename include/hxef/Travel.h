#pragma once

#include <RE/Fallout.h>

#include <cstdint>
#include <string_view>

// Moves of the player that vanilla makes itself under a loading screen: the
// marker a fast travel may land on, and the bare position request that a door
// or coc makes.
namespace hxef::Travel
{
	// The ref's cell. A far ref has no parent cell while its cell is not
	// loaded, and vanilla's own GetWorldspace then asks the saved one.
	[[nodiscard]] const RE::TESObjectCELL* CellOf(const RE::TESObjectREFR& a_ref);

	// The ref's worldspace, nothing for a ref inside.
	[[nodiscard]] RE::TESWorldSpace* WorldOf(const RE::TESObjectREFR& a_ref);

	// The cell's worldspace, nothing for a cell inside or no cell.
	[[nodiscard]] RE::TESWorldSpace* WorldOf(const RE::TESObjectCELL* a_cell);

	// A marker with a heading and no 3D, vanilla's XMarkerHeading (Fallout4.esm
	// 0x34), at a_point in a_world facing a_heading, for vanilla's travel to
	// land on. Empty when it cannot be made or does not stand in a_world.
	[[nodiscard]] RE::ObjectRefHandle MakeMarker(RE::TESWorldSpace& a_world, const RE::NiPoint3& a_point, float a_heading);

	// Disables and deletes the marker, so it never stays in the world. An
	// empty or stale handle does nothing.
	void RemoveMarker(RE::ObjectRefHandle a_marker);

	// A place in a worldspace and the angle the player faces there.
	struct Place
	{
		RE::TESWorldSpace* world = nullptr;
		RE::NiPoint3       point;
		RE::NiPoint3       angle;
	};

	// What AskMove did.
	enum class Asked : std::uint8_t
	{
		kTaken,      // vanilla runs the move at its next position request pass
		kNoPlayer,   // there is no player
		kNoWorld,    // the place has no worldspace
		kCellTests,  // vanilla runs a cell test, which QueueFastTravel refuses too
		kWaiting,    // another position request already waits, and stays
	};

	// Asks vanilla to move the player to a_to under a loading screen, as a door
	// or coc does: no marker, no time, no weight test, no followers and no
	// change of the weather. Vanilla calls a_arrived(a_data) right after its
	// move, still under the screen, and then sharpens the place's textures
	// before the screen closes. Only from inside vanilla's travel, where vanilla
	// has taken its own request and no other thread writes one.
	[[nodiscard]] Asked AskMove(const Place& a_to, RE::PLAYER_TARGET_LOC::ArrivalFunc_t* a_arrived = nullptr, void* a_data = nullptr);

	// a_asked as words for a log line, such as "vanilla runs a cell test".
	[[nodiscard]] std::string_view Words(Asked a_asked);
}
