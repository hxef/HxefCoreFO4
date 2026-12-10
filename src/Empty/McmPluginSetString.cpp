#include "hxef/Mcm.h"

// Mcm::PluginSetString for a plugin that defines none: no text field. Alone in
// its file, so the linker takes it only then, see ARCHITECTURE.md.
std::optional<bool> hxef::Mcm::PluginSetString(std::string_view, std::string_view)
{
	return std::nullopt;
}
