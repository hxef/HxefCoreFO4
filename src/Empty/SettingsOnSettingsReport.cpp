#include "hxef/Settings.h"

// Settings::OnSettingsReport for a plugin that defines none: no line. Alone in
// its file, so the linker takes it only then, see ARCHITECTURE.md.
void hxef::Settings::OnSettingsReport()
{}
