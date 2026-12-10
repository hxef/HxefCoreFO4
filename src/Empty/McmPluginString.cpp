#include "hxef/Mcm.h"

// Mcm::PluginString for a plugin that defines none: no text field. Alone in its
// file, so the linker takes it only then, see ARCHITECTURE.md.
std::optional<std::string> hxef::Mcm::PluginString(std::string_view)
{
	return std::nullopt;
}
