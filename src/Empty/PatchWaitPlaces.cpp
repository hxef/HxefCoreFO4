#include "hxef/Patch/Patch.h"

// Patch::WaitPlaces for a plugin that defines none: no place. Alone in its
// file, so the linker takes it only then, see ARCHITECTURE.md.
std::span<const hxef::Patch::WaitPlace> hxef::Patch::WaitPlaces()
{
	return {};
}
