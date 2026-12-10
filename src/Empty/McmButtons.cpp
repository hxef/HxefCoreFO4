#include "hxef/Mcm.h"

// Mcm::Buttons for a plugin that defines none: no button. Alone in its file, so
// the linker takes it only then, see ARCHITECTURE.md.
std::span<const hxef::Mcm::Button> hxef::Mcm::Buttons()
{
	return {};
}
