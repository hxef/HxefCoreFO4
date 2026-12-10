#include "hxef/Save.h"

namespace hxef::Save
{
	bool Loading()
	{
		const auto* game = RE::BGSSaveLoadGame::GetSingleton();
		const auto* thread = RE::TLS::GetSingleton();
		return (game && game->IsLoading()) || (thread && thread->flags.any(RE::TLS::Flags::kApplyingSave));
	}

	bool NotRecording()
	{
		const auto* game = RE::BGSSaveLoadGame::GetSingleton();
		const auto* thread = RE::TLS::GetSingleton();
		return !game || !game->IsRecording() || (thread && thread->flags.any(RE::TLS::Flags::kNoChangeRecording));
	}

	bool RecordForced(RE::TESForm& a_form, std::uint32_t a_changes)
	{
		const auto* main = RE::Main::GetSingleton();
		return main && main->onIdle && a_form.AddChangeForced(a_changes);
	}
}
