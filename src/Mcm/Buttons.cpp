#include "hxef/Mcm.h"

#include "Mcm/Bridge.h"
#include "hxef/Box.h"
#include "hxef/Events.h"
#include "hxef/Flash.h"
#include "hxef/Log.h"
#include "hxef/Settings.h"
#include "hxef/Text.h"
#include "hxef/Trace.h"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

// The buttons of the plugin's pages, see Buttons in hxef/Mcm.h, and beside
// them the Lock settings button's function, see Lock.cpp. MCM's movie sits in
// MainMenu.swf, so F4SE's object for the plugin there is where a button looks
// for its function, and its name and help come from the page's GetFullName as
// any other line does. The box a button asks in, Box::Confirm, is here too.
namespace hxef::Mcm
{
	namespace
	{
		using Scaleform::GFx::Value;

		// 1 handler for every button. CreateFunction gives each its place in
		// Buttons as userData. While the settings are locked every button is
		// refused, since each changes settings, and the page is drawn again,
		// so it shows the lock. A press writes no line here, the button's own
		// function writes its trace line.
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
			if (!a_plugin.SetMember(buttons[i].id, function)) {
				Log::WarnOnce(g_warned, "MCM's {:s} button could not be given its function, so it does nothing.", buttons[i].id);
			}
		}
		AddPresetButtons(a_movie, a_plugin);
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

namespace hxef::Box
{
	namespace
	{
		// OK only, so any answer is the end.
		class Told final : public Callback
		{
		public:
			F4_HEAP_REDEFINE_NEW(Told);

		private:
			void Answer(std::uint8_t) override {}
		};

		// Button 0 says yes, any other cancels. The lock is read again where
		// the yes runs, since the page may have been locked meanwhile.
		class Confirmed final : public Callback
		{
		public:
			F4_HEAP_REDEFINE_NEW(Confirmed);

			Confirmed(std::string_view a_owed, std::function<bool()> a_apply, Yes a_when) :
				owed(a_owed), apply(std::move(a_apply)), when(a_when)
			{}

		private:
			void Answer(std::uint8_t a_button) override
			{
				if (a_button != 0 || !apply) {
					return;
				}
				auto yes = [owed = owed, apply = apply] {
					if (Settings::Locked()) {
						return;
					}
					Mcm::WriteOwed(owed);
					if (apply()) {
						Mcm::RefreshSoon();
					}
				};
				if (when == Yes::kAsBoxCloses || !Events::Later(yes)) {
					yes();
				}
			}

			std::string           owed;
			std::function<bool()> apply;
			Yes                   when;
		};
	}

	void Tell(const std::string& a_body)
	{
		Ask("", a_body.c_str(), { OK_WORD }, new Told);
	}

	void Confirm(const Question& a_question, std::function<bool()> a_apply)
	{
		if (AnyAsked()) {
			Trace::Line("menu", "MCM's {:s} button finds {:s}'s box open, so nothing more opens", a_question.button, Name());
			return;
		}
		if (a_question.about.empty()) {
			Trace::Line("menu", "MCM's {:s} button asks", a_question.button);
		} else {
			Trace::Line("menu", "MCM's {:s} button asks about {:s}", a_question.button, a_question.about);
		}
		Ask("", a_question.body.c_str(), { a_question.yes, CANCEL_WORD },
			new Confirmed(a_question.owed, std::move(a_apply), a_question.when), a_question.start);
	}
}
