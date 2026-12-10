#include "hxef/Plugin.h"

// OnLoadRecheck for a plugin that defines none: no work. Alone in its file, so
// the linker takes it only then, see ARCHITECTURE.md.
void hxef::OnLoadRecheck(const F4SE::MessagingInterface::Message&, hxef::Moment)
{}
