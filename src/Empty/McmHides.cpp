#include "hxef/Mcm.h"

// Mcm::Hides for a plugin that defines none: no hide. Alone in its file, so the
// linker takes it only then, see ARCHITECTURE.md.
std::span<const hxef::Mcm::Hide> hxef::Mcm::Hides()
{
	return {};
}
