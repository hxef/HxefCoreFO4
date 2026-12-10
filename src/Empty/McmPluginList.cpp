#include "hxef/Mcm.h"

// Mcm::PluginList for a plugin that defines none: no list. Alone in its file,
// so the linker takes it only then, see ARCHITECTURE.md.
std::optional<std::vector<std::string>> hxef::Mcm::PluginList(std::string_view)
{
	return std::nullopt;
}
