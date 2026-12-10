#include "hxef/Settings.h"

#include <variant>
#include <vector>

// Settings::EverySwitch for a plugin that defines none: the switches of
// EverySetting, in its order, none when it is empty. Alone in its file, so the
// linker takes it only then, see ARCHITECTURE.md.
std::span<hxef::Settings::Live<bool>* const> hxef::Settings::EverySwitch()
{
	static const auto switches = [] {
		std::vector<Live<bool>*> all;
		for (const auto& setting : EverySetting()) {
			if (auto* const* on = std::get_if<Live<bool>*>(&setting)) {
				all.push_back(*on);
			}
		}
		return all;
	}();
	return switches;
}
