#include "hxef/Mcm.h"

#include "Mcm/Bridge.h"
#include "hxef/Flash.h"
#include "hxef/Settings.h"
#include "hxef/Text.h"
#include "hxef/Trace.h"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

// The buttons of the plugin's pages, see Buttons in hxef/Mcm.h, and beside
// them the Lock settings button's function, see Lock.cpp. MCM's movie sits in
// MainMenu.swf, so F4SE's object for the plugin there is where a button looks
// for its function, and its name and help come from the page's GetFullName as
// any other line does.
namespace hxef::Mcm
{
	namespace
	{
		using Scaleform::GFx::Value;

		// 1 handler for every button. CreateFunction gives each its place in
		// Buttons as userData. While the settings are locked every button is
		// refused, since each changes settings, and the page is drawn again,
		// so it shows the lock.
		class Pressed final : public Scaleform::GFx::FunctionHandler
		{
		public:
			void Call(const Params& a_params) override
			{
				const auto buttons = Buttons();
				const auto place = reinterpret_cast<std::uintptr_t>(a_params.userData);
				if (place >= buttons.size() || !buttons[place].press) {
					return;
				}
				if (Settings::Locked()) {
					REX::DEBUG("MCM's {:s} button is refused, as {:s}'s settings are locked.", buttons[place].id, Name());
					RefreshSoon();
					return;
				}
				Trace::Line("menu", "MCM's {:s} button is pressed", buttons[place].id);
				buttons[place].press();
			}
		};

		Pressed g_pressed;

		// Said once a session, since the movie loads at every pause.
		std::atomic<bool> g_warned{ false };
	}

	void AddButtons(Scaleform::GFx::Movie& a_movie, Scaleform::GFx::Value& a_plugin)
	{
		if (!a_plugin.IsObject()) {
			return;
		}
		const auto buttons = Buttons();
		for (std::size_t i = 0; i < buttons.size(); i++) {
			Value function;
			a_movie.CreateFunction(&function, &g_pressed, reinterpret_cast<void*>(static_cast<std::uintptr_t>(i)));
			if (!a_plugin.SetMember(buttons[i].id, function) && !g_warned.exchange(true)) {
				REX::WARN("MCM's {:s} button could not be given its function, so it does nothing.", buttons[i].id);
			}
		}
		AddLock(a_movie, a_plugin);
	}

	std::optional<std::string> ButtonText(std::string_view a_id)
	{
		const auto help = a_id.ends_with(Text::MENU_HELP);
		const auto id = help ? a_id.substr(0, a_id.size() - Text::MENU_HELP.size()) : a_id;
		for (const auto& button : Buttons()) {
			if (id == button.id) {
				return Flash::HtmlEscaped(Text::Pick(help ? button.help : button.name));
			}
		}
		return std::nullopt;
	}
}
