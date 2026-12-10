#include "hxef/Movies.h"

// Movies::OnMovie for a plugin that defines none: no work. Alone in its file,
// so the linker takes it only then, see ARCHITECTURE.md.
void hxef::Movies::OnMovie(Scaleform::GFx::Movie&, std::string_view, Scaleform::GFx::Value*)
{}
