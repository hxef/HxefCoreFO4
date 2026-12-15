#include "hxef/FormKey.h"

#include "hxef/ListFiles.h"

#include <format>

namespace hxef::FormKey
{
	std::string Of(RE::TESFormID a_id)
	{
		if (ListFiles::Made(a_id)) {
			return std::format("made|{:08X}", a_id);
		}
		const auto* plugin = ListFiles::PluginOf(a_id);
		return plugin ? ListFiles::Spelled(*plugin, ListFiles::LocalOf(*plugin, a_id)) : std::format("?|{:08X}", a_id);
	}

	std::string Of(const RE::TESForm* a_form)
	{
		return a_form ? Of(a_form->GetFormID()) : std::string{ "none" };
	}
}
