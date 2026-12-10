#pragma once

#include "hxef/Plugin.h"

#include <string_view>

// The plugin's one entry point for Fallout 4's menu movies. Every menu is a
// Flash movie, and F4SE calls a registered function with each movie as it
// loads. F4SE takes one registration per plugin, so this registers once and
// hands every movie to every feature that runs, see Feature.h.
//
// As the main or pause menu's movie, MainMenu.swf, loads, every place is read
// back first, and the Settings line and the summary follow when what they say
// changed, see Patch::Recheck, and the MCM page's buttons get their functions,
// see Mcm::Buttons. The message box movie gets the button a box starts on,
// its background and the presses it takes, see Box::OnMovieLoaded. Then
// OnMovie, then every row's OnMovieLoaded. OnMovieRecheck runs first and again
// between the recheck and the buttons.
namespace hxef::Movies
{
	// Registers with F4SE, which only accepts Scaleform registrations while the
	// plugin loads. Run calls it.
	void Install();

	// Whether a movie's file name is a_name, ignoring case, since Fallout 4's
	// own file names are not consistent about it.
	bool IsMovie(std::string_view a_file, std::string_view a_name);

	// A movie's file name, such as HUDMenu.swf, or empty when the game gives
	// none. It lives as long as the movie.
	[[nodiscard]] std::string_view FileOf(const Scaleform::GFx::Movie& a_movie);

	// Defined by the plugin. Called for every movie as it loads, before any
	// row's OnMovieLoaded and whatever the rows' switches say. a_plugin is
	// F4SE's object for this plugin inside the movie, or nullptr. The library
	// puts the MCM page's buttons there itself. An empty body is fine.
	void OnMovie(Scaleform::GFx::Movie& a_movie, std::string_view a_file, Scaleform::GFx::Value* a_plugin);

	// Defined by the plugin. Called twice for every movie as it loads, whatever
	// the rows' switches say: kBefore before the library's own work for it,
	// kAfter once the main or pause menu's movie has been read back, before
	// MCM's buttons are put on it. For any other movie kAfter comes at the same
	// place, before the message box movie's work and OnMovie. So work the
	// recheck must see goes before it, and work that needs what the recheck
	// found goes after it. An empty body is fine.
	void OnMovieRecheck(Scaleform::GFx::Movie& a_movie, std::string_view a_file, Moment a_moment);
}
