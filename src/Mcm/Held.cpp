#include "Mcm/Bridge.h"

#include "hxef/Mcm.h"
#include "hxef/Settings.h"

// A change the plugin's Followed hears, held within its row's ends first for
// a plugin with Options::holdNumbers.
namespace hxef::Mcm
{
	void HoldAndFollow(const Settings::Named& a_setting)
	{
		if (Given().holdNumbers) {
			Settings::HoldInRange(&a_setting);
		}
		Followed(a_setting);
	}
}
