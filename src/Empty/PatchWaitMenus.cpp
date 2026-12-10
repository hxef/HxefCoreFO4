#include "hxef/Patch/Patch.h"

// Patch::WaitMenus for a plugin that defines none: no menu. Alone in its file,
// so the linker takes it only then, see ARCHITECTURE.md.
std::span<const hxef::Patch::WaitMenu> hxef::Patch::WaitMenus()
{
	return {};
}
