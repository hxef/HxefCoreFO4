#include "Mcm/Bridge.h"

#include "hxef/ListFiles.h"
#include "hxef/Text.h"

#include <algorithm>
#include <optional>
#include <string_view>

// The main page's line that counts the plugin's .ini lists, for a plugin
// whose Options::listFolders names them. The words are Text::MenuLine's. A
// line of the plugin's own PageLines with the same id wins, as for every
// line the library answers.
namespace hxef::Mcm
{
	namespace
	{
		bool Counts()
		{
			return !Given().listFolders.empty();
		}
	}

	std::optional<bool> ListsShows(std::string_view a_id)
	{
		if (!Counts() || a_id != ListFiles::LINES_SHOWN_ID) {
			return std::nullopt;
		}
		return ListFiles::Last(Given().listFolders).Any();
	}

	bool ListsGrey(std::string_view a_id)
	{
		return Counts() && a_id == ListFiles::LINES_ID && std::ranges::none_of(Text::PageLines(), [a_id](const Text::PageLine& a_line) { return a_line.id == a_id; });
	}
}
