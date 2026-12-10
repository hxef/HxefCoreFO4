#include "hxef/Settings.h"

// Settings::MasterSwitch for a plugin that defines none: no master switch.
// Alone in its file, so the linker takes it only then, see ARCHITECTURE.md.
hxef::Settings::Live<bool>* hxef::Settings::MasterSwitch()
{
	return nullptr;
}
