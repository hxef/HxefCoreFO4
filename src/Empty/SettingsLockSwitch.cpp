#include "hxef/Settings.h"

// Settings::LockSwitch for a plugin that defines none: no lock. Alone in its
// file, so the linker takes it only then, see ARCHITECTURE.md.
hxef::Settings::Live<bool>* hxef::Settings::LockSwitch()
{
	return nullptr;
}
