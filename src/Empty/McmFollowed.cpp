#include "hxef/Mcm.h"

// Mcm::Followed for a plugin that defines none: no work. Alone in its file, so
// the linker takes it only then, see ARCHITECTURE.md.
void hxef::Mcm::Followed(const hxef::Settings::Named&)
{}
