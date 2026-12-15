#include "hxef/Box.h"

#include "UI/BoxAsked.h"
#include "hxef/Parts.h"
#include "hxef/Patch/Link.h"
#include "hxef/Patch/Patch.h"
#include "hxef/Trace.h"

#include <cstdint>
#include <format>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// The plugin's boxes, Tab and Escape on them, and asking. What the box does in
// the message box movie is in BoxMovie.cpp.
namespace hxef::Box
{
	namespace
	{
		// -------------------------------------------------------------------
		// The plugin's boxes
		// -------------------------------------------------------------------

		// Every callback of the plugin's that still lives. They are compared,
		// never read through. The game frees one once its box is done, on
		// whichever thread that is, so a lock guards the list.
		std::mutex          g_askedLock;
		std::vector<Asked>  g_asked;
		std::uint64_t       g_lastNumber = 0;

		// The names Install patches its 2 places by.
		constexpr std::string_view KEYS_PLACE = "box keys"sv;
		constexpr std::string_view PAUSE_PLACE = "box pause key"sv;
	}

	// Another mod that keeps these places only costs the 2 keys, never the
	// box or its answer.
	std::string_view KeysTail(std::string_view a_what, bool a_written)
	{
		if (a_what != KEYS_PLACE && a_what != PAUSE_PLACE) {
			return {};
		}
		static const std::string kept = std::format(" Tab and Escape close {:s}'s box as its CANCEL button does.", Name());
		static const std::string unwritten = std::format(" Tab and Escape may not close {:s}'s box then, but its CANCEL button does.", Name());
		return a_written ? kept : unwritten;
	}

	std::optional<Asked> Find(const RE::IMessageBoxCallback* a_callback)
	{
		const std::scoped_lock l{ g_askedLock };
		for (const auto& asked : g_asked) {
			if (asked.callback == a_callback) {
				return asked;
			}
		}
		return std::nullopt;
	}

	void StartAt(const RE::IMessageBoxCallback* a_callback, std::uint32_t a_start, std::uint32_t a_buttons)
	{
		const std::scoped_lock l{ g_askedLock };
		for (auto& asked : g_asked) {
			if (asked.callback == a_callback) {
				asked.start = a_start;
				asked.buttons = a_buttons;
			}
		}
	}

	void Drawn(const RE::IMessageBoxCallback* a_callback)
	{
		const std::scoped_lock l{ g_askedLock };
		for (auto& asked : g_asked) {
			if (asked.callback == a_callback) {
				asked.drawn = true;
			}
		}
	}

	namespace
	{
		// Notes that a_callback's box cancels by button a_last.
		void CancelsBy(const RE::IMessageBoxCallback* a_callback, std::uint8_t a_last)
		{
			const std::scoped_lock l{ g_askedLock };
			for (auto& asked : g_asked) {
				if (asked.callback == a_callback) {
					asked.last = a_last;
				}
			}
		}

		// The plugin's box a_menu shows, or nothing for a vanilla box, another
		// mod's or none.
		std::optional<Asked> Shown(const RE::MessageBoxMenu& a_menu)
		{
			const auto* message = a_menu.GetRuntimeData().currentMessage;
			return message ? Find(message->callback.get()) : std::nullopt;
		}

		// -------------------------------------------------------------------
		// Tab and Escape
		// -------------------------------------------------------------------

		// What the game does before the plugin: the message box's answer to a
		// key let go, which is none, and whether the pause key's handler takes
		// an input. That handler takes Escape before any menu hears it and
		// only stops it while a message box is up.
		REL::Relocation<bool (*)(RE::IMenu*, const RE::BSFixedString&)>         _OnButtonEventRelease;
		REL::Relocation<bool (*)(RE::BSInputEventUser*, const RE::InputEvent*)> _PauseShouldHandleEvent;

		// Whether each place is still the plugin's, see Patch::PatchSlot. The
		// pause hook asks the keys place too, so Escape stays the handler's
		// while no hook presses for it.
		Patch::LinkBase g_keysLink;
		Patch::LinkBase g_pauseLink;

		// What menu mode calls the Cancel key, Tab or B, and Escape, which
		// keeps its name from play.
		constexpr auto CANCEL_KEY = "Cancel"sv;
		constexpr auto PAUSE_KEY = "Pause"sv;

		// On the plugin's box the Cancel key and Escape press its last button
		// as they are let go, as a click does, and go no further. So the box's
		// own Cancel press on AE never answers it a second time. On OG it has
		// no such press. Every other key and every other box go as the game
		// has them. The hooks read Holds, so the box answers these keys while
		// a master switch is off too.
		void PressLast(RE::MessageBoxMenu& a_menu, const Asked& a_asked, const RE::BSFixedString& a_key)
		{
			Trace::Line("menu", "{:s}'s box {:d} heard {:s} let go and presses its last button", Name(), a_asked.number, a_key.c_str());
			a_menu.OnButtonPress(a_asked.last);
		}

		// The box hears the keys here only when the pause key's handler did
		// not take them first, see PauseShouldHandleEventHk.
		bool OnButtonEventReleaseHk(RE::IMenu* a_this, const RE::BSFixedString& a_key)
		{
			if (g_keysLink.Holds() && (a_key == CANCEL_KEY || a_key == PAUSE_KEY)) {
				auto* menu = static_cast<RE::MessageBoxMenu*>(a_this);
				if (const auto asked = Shown(*menu)) {
					PressLast(*menu, *asked, a_key);
					return true;
				}
			}
			return _OnButtonEventRelease(a_this, a_key);
		}

		// The pause key's handler hears a key before every menu and before
		// the handlers other mods add after it. MCM's is one of those and
		// hears every key while MCM is open, so the Cancel key and Escape on
		// the plugin's box would also take MCM back out of its page. So while
		// the plugin's box is on screen, this handler stops both keys for
		// everything after it, press, hold and release, and the release
		// presses the box's last button. Escape never reaches the pause menu
		// that way either. The game hands the menus each key on the same
		// thread right after this handler, and the box pauses the game, so
		// the press runs where the box's own key handling would.
		bool PauseShouldHandleEventHk(RE::BSInputEventUser* a_this, const RE::InputEvent* a_event)
		{
			const auto* button = a_event->As<RE::ButtonEvent>();
			if (g_pauseLink.Holds() && g_keysLink.Holds() && button && AnyAsked()) {
				const auto& key = button->QUserEvent();
				if (key == CANCEL_KEY || key == PAUSE_KEY) {
					const auto* ui = RE::UI::GetSingleton();
					const auto  menu = ui ? ui->GetMenu<RE::MessageBoxMenu>() : nullptr;
					if (const auto asked = menu ? Shown(*menu) : std::nullopt) {
						// The event sits in Fallout 4's own input queue, const
						// only in this signature, and kStop tells every handler
						// and menu after this one to skip it.
						auto* stopped = const_cast<RE::InputEvent*>(a_event);
						stopped->handled = RE::InputEvent::HANDLED_RESULT::kStop;
						if (!button->QPressed() && button->QHeldDownSecs() >= 0.0F) {
							PressLast(*menu, *asked, key);
						}
						return false;
					}
				}
			}
			return _PauseShouldHandleEvent(a_this, a_event);
		}
	}

	// -------------------------------------------------------------------
	// Install
	// -------------------------------------------------------------------

	// Both places belong to the part of the row that runs this.
	void Install()
	{
		const auto keys = Patch::PatchSlot(RE::MessageBoxMenu::VTABLE[0], { 0x0F, 0x0F }, OnButtonEventReleaseHk, KEYS_PLACE.data(), NO_PART,
			true, &g_keysLink);
		const auto pause = Patch::PatchSlot(RE::VTABLE::MenuOpenHandler[0], { 0x01, 0x01 }, PauseShouldHandleEventHk, PAUSE_PLACE.data(),
			NO_PART, true, &g_pauseLink);
		_OnButtonEventRelease = keys.value_or(0);
		_PauseShouldHandleEvent = pause.value_or(0);
		if (keys && pause) {
			REX::INFO("Tab and Escape close {:s}'s boxes as their CANCEL button does.", Name());
		} else {
			REX::WARN("Tab and Escape may leave {:s}'s boxes open, so close them with their CANCEL button.", Name());
		}
	}

	// -------------------------------------------------------------------
	// Callbacks
	// -------------------------------------------------------------------

	Callback::Callback()
	{
		const std::scoped_lock l{ g_askedLock };
		g_asked.push_back({ this, ++g_lastNumber });
	}

	Callback::~Callback()
	{
		const std::scoped_lock l{ g_askedLock };
		std::erase_if(g_asked, [this](const Asked& a_asked) { return a_asked.callback == this; });
	}

	void Callback::operator()(std::uint8_t a_button)
	{
		if (const auto asked = Find(this)) {
			Trace::Line("menu", "{:s}'s box {:d} is answered by row {:d} of {:d}", Name(), asked->number, a_button, asked->last + 1);
		}
		Answer(a_button);
	}

	// -------------------------------------------------------------------
	// Asking
	// -------------------------------------------------------------------

	bool AnyAsked()
	{
		const std::scoped_lock l{ g_askedLock };
		return !g_asked.empty();
	}

	void Ask(const char* a_title, const char* a_body, const std::vector<std::string>& a_buttons, Callback* a_callback,
		std::uint32_t a_start)
	{
		if (a_buttons.empty()) {
			delete a_callback;
			return;
		}

		// The Cancel key presses the last button. Most vanilla boxes give it
		// no button, -1.
		const auto wayOut = static_cast<std::uint8_t>(a_buttons.size() - 1);
		CancelsBy(a_callback, wayOut);

		// A box that never opens returns the cancel button, so whatever waits
		// on the answer can carry on.
		auto* messages = RE::MessageMenuManager::GetSingleton();
		if (!messages) {
			(*a_callback)(wayOut);
			delete a_callback;
			return;
		}

		RE::BSScrapArray<RE::BSString> buttons;
		for (const auto& button : a_buttons) {
			buttons.emplace_back().Set(button.c_str(), 0);
		}
		if (a_start == NO_ROW || (a_start > 0 && a_start < a_buttons.size())) {
			StartAt(a_callback, a_start, static_cast<std::uint32_t>(a_buttons.size()));
		}

		// MessageMenuManager::Create takes 4 labels and has no OG ID, so the
		// box goes through the function underneath, which counts nothing. The
		// box is modal and shows even when the box before it said the same.
		messages->QueueMessage(a_title, a_body, a_callback, RE::WARNING_TYPES::kDefault, &buttons, true, false, wayOut);
	}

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
	}

	void Tell(const std::string& a_body)
	{
		Ask("", a_body.c_str(), { OK_WORD }, new Told);
	}
}
