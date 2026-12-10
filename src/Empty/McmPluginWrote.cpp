#include "hxef/Mcm.h"

// Mcm::PluginWrote for a plugin that defines none: no new draw. Alone in its
// file, so the linker takes it only then, see ARCHITECTURE.md.
bool hxef::Mcm::PluginWrote(const std::filesystem::path&)
{
	return false;
}
