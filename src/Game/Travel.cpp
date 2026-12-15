#include "hxef/Travel.h"

#include "hxef/Forms.h"
#include "hxef/Vanilla.h"

namespace hxef::Travel
{
	namespace
	{
		// XMarkerHeading of Fallout4.esm, a marker with a heading and no 3D.
		constexpr RE::TESFormID MARKER_BASE = 0x34;
	}

	const RE::TESObjectCELL* CellOf(const RE::TESObjectREFR& a_ref)
	{
		const auto* cell = a_ref.GetParentCell();
		return cell ? cell : a_ref.GetSaveParentCell();
	}

	RE::TESWorldSpace* WorldOf(const RE::TESObjectREFR& a_ref)
	{
		return WorldOf(CellOf(a_ref));
	}

	RE::TESWorldSpace* WorldOf(const RE::TESObjectCELL* a_cell)
	{
		return a_cell && !a_cell->IsInterior() ? a_cell->worldSpace : nullptr;
	}

	RE::ObjectRefHandle MakeMarker(RE::TESWorldSpace& a_world, const RE::NiPoint3& a_point, float a_heading)
	{
		auto* base = FormIn<RE::TESObjectSTAT>(MARKER_BASE, Vanilla::MASTER);
		auto* data = RE::TESDataHandler::GetSingleton();
		if (!base || !data) {
			return {};
		}
		RE::NEW_REFR_DATA request;
		request.location = a_point;
		request.direction = { 0.0F, 0.0F, a_heading };
		request.object = base;
		request.world = &a_world;
		request.initializeScripts = false;
		const auto handle = data->CreateReferenceAtLocation(request);
		const auto marker = handle.get();
		if (!marker || WorldOf(*marker) != &a_world) {
			RemoveMarker(handle);
			return {};
		}
		return handle;
	}

	void RemoveMarker(RE::ObjectRefHandle a_marker)
	{
		if (const auto marker = a_marker.get(); marker && !marker->IsDeleted()) {
			marker->Disable();
			marker->SetDelete(true);
		}
	}

	Asked AskMove(const Place& a_to, RE::PLAYER_TARGET_LOC::ArrivalFunc_t* a_arrived, void* a_data)
	{
		auto*       player = RE::PlayerCharacter::GetSingleton();
		const auto* tes = RE::TES::GetSingleton();
		if (!player) {
			return Asked::kNoPlayer;
		}
		if (!a_to.world) {
			return Asked::kNoWorld;
		}
		// QueueFastTravel's own test, asked first on both runtimes.
		if (!tes || tes->runningCellTests || tes->runningCellTests2) {
			return Asked::kCellTests;
		}
		auto& request = player->queuedTargetLoc;
		if (request.isValid) {
			return Asked::kWaiting;
		}
		// Every field, to the values vanilla clears it to, so nothing rests on
		// what an earlier request left. The weather stays: vanilla's travel
		// that ran before already set the sky's fast travel flag.
		request.world = a_to.world;
		request.interior = nullptr;
		request.transitionTel = nullptr;
		request.location = a_to.point;
		request.angle = a_to.angle;
		request.walkThroughDoor = nullptr;
		request.arrivalFunc = a_arrived;
		request.arrivalFuncData = a_data;
		request.furnitureRef = {};
		request.fastTravelMarker = {};
		request.fastTravelDist = 0.0F;
		request.resetWeather = false;
		request.allowAutoSave = true;
		request.preventLoadMenu = false;
		request.skyTransition = false;
		// Last, as vanilla's own store writes it.
		request.isValid = true;
		return Asked::kTaken;
	}

	std::string_view Words(Asked a_asked)
	{
		using namespace std::literals;
		switch (a_asked) {
		case Asked::kTaken:
			return "vanilla took the request"sv;
		case Asked::kNoPlayer:
			return "there is no player"sv;
		case Asked::kNoWorld:
			return "the place has no worldspace"sv;
		case Asked::kCellTests:
			return "vanilla runs a cell test"sv;
		case Asked::kWaiting:
			return "another position request already waits"sv;
		}
		return "the request was not asked"sv;
	}
}
