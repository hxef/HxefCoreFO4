#include "hxef/Mcm.h"

// Mcm::PluginText for a plugin that defines none: every id left to the library.
// Alone in its file, so the linker takes it only then, see ARCHITECTURE.md.
std::optional<std::string> hxef::Mcm::PluginText(std::string_view)
{
	return std::nullopt;
}
