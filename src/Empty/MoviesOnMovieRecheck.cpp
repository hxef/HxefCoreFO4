#include "hxef/Movies.h"

// Movies::OnMovieRecheck for a plugin that defines none: no work. Alone in its
// file, so the linker takes it only then, see ARCHITECTURE.md.
void hxef::Movies::OnMovieRecheck(Scaleform::GFx::Movie&, std::string_view, hxef::Moment)
{}
