#include "hxef/Feature.h"

#include <algorithm>
#include <cctype>
#include <string_view>

// The lookups of Feature.h over the plugin's Features.
namespace hxef
{
	const Feature* FeatureNamed(std::string_view a_name)
	{
		const auto same = [&](const Feature& a_row) {
			return std::ranges::equal(std::string_view{ a_row.name }, a_name, [](char a_l, char a_r) {
				return std::tolower(static_cast<unsigned char>(a_l)) == std::tolower(static_cast<unsigned char>(a_r));
			});
		};
		const auto features = Features();
		const auto it = std::ranges::find_if(features, [&](const Feature& a_row) { return a_row.part != NO_PART && same(a_row); });
		return it != features.end() ? &*it : nullptr;
	}

	Part PartOf(const Settings::Named& a_switch)
	{
		for (const auto& row : Features()) {
			if (row.on && row.part != NO_PART && row.on.Setting() == &a_switch) {
				return row.part;
			}
		}
		return NO_PART;
	}
}
