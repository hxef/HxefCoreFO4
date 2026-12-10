#include "hxef/Mcm.h"

#include <algorithm>

// The hidden switches that hide rows of the plugin's pages while a setting
// makes them moot. The rows are the plugin's, see Hides in Mcm.h.
namespace hxef::Mcm
{
	const Hide* HideOf(std::string_view a_id)
	{
		const auto hides = Hides();
		const auto it = std::ranges::find(hides, a_id, &Hide::id);
		return it != hides.end() ? &*it : nullptr;
	}
}
