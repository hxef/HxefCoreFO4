#include "hxef/Mcm.h"

// Mcm::PluginPageWork for a plugin that defines none: no work. Alone in its
// file, so the linker takes it only then, see ARCHITECTURE.md.
bool hxef::Mcm::PluginPageWork(Scaleform::GFx::Value&)
{
	return false;
}
