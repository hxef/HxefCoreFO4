#include "hxef/Movies.h"

#include "hxef/Box.h"
#include "hxef/Feature.h"
#include "hxef/Mcm.h"
#include "hxef/Patch/Patch.h"
#include "hxef/Settings.h"

#include <Scaleform/G/GFx_MovieDef.h>

#include <algorithm>
#include <cctype>

namespace hxef::Movies
{
	namespace
	{
		// -------------------------------------------------------------------
		// Each movie as it loads
		// -------------------------------------------------------------------

		// F4SE calls this for every menu movie. The second argument is F4SE's
		// object for this plugin inside the movie, which MCM's buttons call
		// the functions of, see Mcm::Buttons.
		bool MovieLoaded(Scaleform::GFx::Movie* a_movie, Scaleform::GFx::Value* a_plugin)
		{
			const auto* definition = a_movie ? a_movie->GetMovieDef() : nullptr;
			if (!definition || !definition->GetFileURL()) {
				return true;
			}
			const auto file = FileOf(*a_movie);
			OnMovieRecheck(*a_movie, file, Moment::kBefore);

			// The main and pause menus share this movie. Checked before any row
			// adds to it, so what shows there is up to date. The Settings line
			// and the summary follow only when what they say changed, by the
			// recheck or by a held set that ran again since the last summary.
			const auto mainMenu = IsMovie(file, "MainMenu.swf"sv);
			if (mainMenu) {
				if (Patch::Recheck("the main or pause menu opens") || Patch::KeepSummary(Patch::Summary())) {
					Settings::ReportLine();
				}
			}
			OnMovieRecheck(*a_movie, file, Moment::kAfter);
			// MCM's movie sits in this one, so its buttons look for their
			// functions on the plugin's object here.
			if (mainMenu && a_plugin) {
				Mcm::AddButtons(*a_movie, *a_plugin);
			}
			// The message box movie, for the button a box starts on, its
			// background and the presses it takes.
			Box::OnMovieLoaded(*a_movie, file);

			// The plugin's own work for each movie, whatever the switches say.
			OnMovie(*a_movie, file, a_plugin);

			for (const auto& feature : Features()) {
				// A row left to another mod adds nothing, so nothing it adds
				// runs without the hooks it works with.
				if (feature.Runs() && feature.OnMovieLoaded) {
					feature.OnMovieLoaded(*a_movie, file);
				}
			}
			return true;
		}
	}

	// -------------------------------------------------------------------
	// Which movie it is
	// -------------------------------------------------------------------

	bool IsMovie(std::string_view a_file, std::string_view a_name)
	{
		return std::ranges::equal(a_file, a_name, [](char a_lhs, char a_rhs) {
			return std::tolower(static_cast<unsigned char>(a_lhs)) == std::tolower(static_cast<unsigned char>(a_rhs));
		});
	}

	std::string_view FileOf(const Scaleform::GFx::Movie& a_movie)
	{
		const auto* definition = a_movie.GetMovieDef();
		const auto* url = definition ? definition->GetFileURL() : nullptr;
		if (!url) {
			return {};
		}

		// The URL is a path such as Interface/HUDMenu.swf, and the file name
		// says which menu it is.
		const auto path = std::string_view{ url };
		const auto slash = path.find_last_of("/\\");
		return slash == std::string_view::npos ? path : path.substr(slash + 1);
	}

	// -------------------------------------------------------------------
	// Joining Fallout 4's menus
	// -------------------------------------------------------------------

	void Install()
	{
		const auto* scaleform = F4SE::GetScaleformInterface();
		if (!scaleform || !scaleform->Register(F4SE::GetPluginName(), MovieLoaded)) {
			const auto cost = Given().menusCost;
			if (cost.empty()) {
				REX::ERROR("Could not add {:s} to Fallout 4's menus, so {:s}'s settings page cannot answer.", Name(), Name());
			} else {
				REX::ERROR("Could not add {:s} to Fallout 4's menus, so {:s}.", Name(), cost);
			}
		}
	}
}
