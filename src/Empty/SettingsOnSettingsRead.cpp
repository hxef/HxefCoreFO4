#include "hxef/Settings.h"

// Settings::OnSettingsRead for a plugin that defines none: no work. Alone in
// its file, so the linker takes it only then, see ARCHITECTURE.md.
void hxef::Settings::OnSettingsRead()
{}
