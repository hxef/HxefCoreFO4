#include "Mcm/Bridge.h"

#include "Mcm/Notes.h"
#include "hxef/Box.h"
#include "hxef/Flash.h"
#include "hxef/Mcm.h"
#include "hxef/Settings.h"
#include "hxef/Text.h"
#include "hxef/Trace.h"

#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>

// The Lock settings button on the plugin's main page, see Mcm.h. A press asks
// first in vanilla's box. LOCK writes the lock switch into the custom ini at
// once, not after the half second a row's change waits, locks the session and
// has MCM draw the page again, so the buttons go and the grey line stands in
// their place. From then on Bridge.cpp refuses every change but those of Log
// detail and Log files kept, Buttons.cpp every button, and the plugin's other
// pages show their rows greyed and shut, as below. Only an edit of an ini file
// and a game restart unlock, see Settings::Locked.
//
// MCM has no greyed row of its own, and it sets each row's colour, alpha
// with it, and builds each row's control again every time it draws the row.
// So the plugin dims the clip that holds every row, which MCM never writes:
// the parent of the list's first row clip, since the list keeps it in a
// member the movie does not show. And it stops the mouse there in the
// capture phase, before any row or control hears it, and Left, Right and
// Enter on the list before MCM's own key handlers, which listen at 0. Up,
// Down, the wheel and the pointer over a row still move and scroll, so a row
// shows its help. A press that gets past all this is refused all the same.
// The main page is never shut, since it holds only Log detail, Log files kept
// and the buttons, which hide themselves while locked.
namespace hxef::Mcm
{
	namespace
	{
		using Scaleform::GFx::Value;

		// The ids config.json gives the button, its 2 hidden switches and its
		// grey line, see LockShows and LockText.
		constexpr std::string_view LOCK_ID = "LockSettings"sv;
		constexpr std::string_view OPEN_ID = "LockSettings:Open"sv;
		constexpr std::string_view SHUT_ID = "LockSettings:Shut"sv;
		constexpr std::string_view LINE = ".line"sv;

		// Vanilla's own button word, which the game translates. The box starts
		// on it, so an Enter or a gamepad's A pressed by mistake locks nothing.
		constexpr const char*   CANCEL_WORD = "$CANCEL";
		constexpr std::uint32_t CANCEL_BUTTON = 1;

		// -------------------------------------------------------------------
		// The button and its box
		// -------------------------------------------------------------------

		// LOCK, after the box. Every change still owed lands in the file
		// first, so the file holds the page as it was locked. The key is
		// written as 1, as its help tells the player to write 0.
		void DoLock()
		{
			auto* lock = Settings::LockSwitch();
			if (!lock || Settings::Locked()) {
				return;
			}
			WriteOwed("lock");
			Settings::Lock();
			lock->SetValue(true);
			const auto kept = Settings::Keep(lock->section, lock->key, "1");
			const auto file = Settings::FileName(Settings::UserFile());
			REX::INFO("The MCM page locked {:s}'s settings. To unlock, set {:s}=0 in {:s} and restart the game.", Name(), lock->key, file);
			if (!kept) {
				REX::WARN("{:s} could not keep {:s}=1, so {:s}'s settings stay locked only until the game quits.", file, lock->key, Name());
			}
			Settings::ReportLine(false);
			RefreshSoon();
		}

		// Button 0, LOCK, locks. CANCEL, Tab and Escape change nothing.
		class Answered final : public Box::Callback
		{
		public:
			F4_HEAP_REDEFINE_NEW(Answered);

		private:
			void Answer(std::uint8_t a_button) override
			{
				if (a_button == 0) {
					DoLock();
				}
			}
		};

		// A press while locked comes from a page drawn before the lock, and
		// one while the box is up or waiting opens no second box.
		class Pressed final : public Scaleform::GFx::FunctionHandler
		{
		public:
			void Call(const Params&) override
			{
				if (Settings::Locked()) {
					REX::DEBUG("MCM's {:s} button finds {:s}'s settings locked already.", LOCK_ID, Name());
					RefreshSoon();
					return;
				}
				if (Box::AnyAsked()) {
					Trace::Line("menu", "MCM's {:s} button finds {:s}'s box open, so nothing more opens", LOCK_ID, Name());
					return;
				}
				Trace::Line("menu", "MCM's {:s} button asks first", LOCK_ID);
				const auto body = Text::MenuLock(Text::LockLine::kBox);
				Box::Ask("", body.c_str(), { Text::MenuLock(Text::LockLine::kButton), CANCEL_WORD }, new Answered, CANCEL_BUTTON);
			}
		};

		Pressed g_pressed;

		// Said once a session, since the movie loads at every pause.
		std::atomic<bool> g_warned{ false };

		// a_value as the debug line of a refused change shows it, a typed text
		// in quotes.
		std::string Shown(const Value& a_value)
		{
			if (a_value.IsBoolean()) {
				return a_value.GetBoolean() ? "true" : "false";
			}
			if (a_value.IsString()) {
				return std::format("\"{:s}\"", a_value.GetString() ? a_value.GetString() : "");
			}
			return std::format("{:g}", Flash::AsNumber(a_value));
		}

		// -------------------------------------------------------------------
		// The greyed rows
		// -------------------------------------------------------------------

		// The alpha of the rows of a locked page, and of every other page.
		constexpr double DIMMED = 0.5;
		constexpr double SHOWN = 1.0;

		// The keys MCM's list changes a value on: Left, Right and Enter.
		constexpr double KEY_LEFT = 37.0;
		constexpr double KEY_RIGHT = 39.0;
		constexpr double KEY_ENTER = 13.0;

		// Before MCM's own listeners, which listen at 0.
		constexpr std::int32_t FIRST = 1000;

		// Set while the plugin has the rows dimmed, so another page gets them
		// back and rows the plugin never dimmed are left alone.
		std::atomic<bool> g_dimmed{ false };

		// Said once a session, as for g_warned.
		std::atomic<bool> g_unheard{ false };

		// The left list's entry of the open page, or a value that is no object.
		Value OpenPage(Value& a_menus)
		{
			const auto mcm = McmMenu(a_menus);
			const auto pages = Flash::Member(LeftList(mcm), "entryList"sv);
			return pages.IsArray() ? PageAt(pages, Flash::Number(mcm, "selectedPage"sv, -1.0)) : Value{};
		}

		// Whether the open page is one of the plugin's while its settings are
		// locked, its main page aside. Of the left list's entries only a page
		// has an owner, see HidePages in Layout.cpp.
		bool LockedPageOpen(Value& a_menus)
		{
			if (!Settings::Locked()) {
				return false;
			}
			const auto open = OpenPage(a_menus);
			return open.IsObject() && Flash::String(open, "modName"sv) == Name() && open.HasMember("ownerModName"sv);
		}

		bool LockedPageOpen(Scaleform::GFx::Movie* a_movie)
		{
			auto menus = a_movie ? Menus(*a_movie) : Value{};
			return menus.IsObject() && LockedPageOpen(menus);
		}

		// The clip MCM's list draws its rows in, or a value that is no object
		// before it has any.
		Value RowHolder(Value& a_list)
		{
			Value      first;
			const auto index = Value(std::uint32_t{ 0 });
			if (!a_list.Invoke("GetClipByIndex", &first, &index, 1) || !first.IsDisplayObject()) {
				return {};
			}
			auto holder = Flash::Member(first, "parent"sv);
			return holder.IsDisplayObject() ? holder : Value{};
		}

		// The clipIndex MCM's list gives an entry it does not draw (int.MAX_VALUE).
		constexpr double UNDRAWN = 2147483647.0;

		// The lock's redraw hides Lock settings, which holds the selection, and
		// draws Log detail in its row clip. The pointer was over that clip
		// already, so MCM hears no new hover, and the mouse, Left and Right
		// reach no row. So the selection goes to the entry that clip draws now.
		// Only on the main page, as a row scrolled out of view is undrawn too.
		void KeepSelectionDrawn(Value& a_menus, Value& a_list)
		{
			const auto open = OpenPage(a_menus);
			const auto entries = Flash::Member(a_list, "entryList"sv);
			if (!open.IsObject() || Flash::String(open, "modName"sv) != Name() || open.HasMember("ownerModName"sv) || !entries.IsArray()) {
				return;
			}
			const auto selected = Flash::Number(a_list, "selectedIndex"sv, -1.0);
			const auto entry = PageAt(entries, selected);
			const auto clip = Flash::Number(a_list, "selectedClipIndex"sv, -1.0);
			if (entry.IsObject() && Flash::Number(entry, "clipIndex"sv, -1.0) == UNDRAWN && Flash::Set(a_list, "selectedClipIndex"sv, Value(clip))) {
				Trace::Line("menu", "MCM's selection leaves the hidden entry {:g} for {:g}, drawn in row clip {:g}", selected, Flash::Number(a_list, "selectedIndex"sv, -1.0), clip);
			}
		}

		// Stops an event on a locked page before MCM hears it: any press of
		// the mouse, or a key MCM changes a value on.
		class Stopper final : public Scaleform::GFx::FunctionHandler
		{
		public:
			explicit Stopper(bool a_keys) :
				keys(a_keys)
			{}

			void Call(const Params& a_params) override
			{
				if (a_params.argCount < 1 || !a_params.args[0].IsObject() || !LockedPageOpen(a_params.movie)) {
					return;
				}
				auto event = a_params.args[0];
				if (keys) {
					const auto code = Flash::Number(event, "keyCode"sv, -1.0);
					if (code != KEY_LEFT && code != KEY_RIGHT && code != KEY_ENTER) {
						return;
					}
				}
				if (Flash::Call(event, "stopImmediatePropagation")) {
					Trace::Line("menu", "{:s} stops MCM's {:s} on its locked page", Name(), Flash::String(event, "type"sv));
				}
			}

		private:
			bool keys;
		};

		// Listens for nothing. A list that has it already has the stoppers.
		class Marker final : public Scaleform::GFx::FunctionHandler
		{
		public:
			void Call(const Params&) override {}
		};

		Stopper g_mouse{ false };
		Stopper g_keys{ true };
		Marker  g_marker;

		// A made up event type that nothing sends, 1 per plugin, such as
		// CSFTLock. A listener of it marks a list that has the stoppers
		// already, since MCM's list takes no member it does not declare. The
		// text lives as long as the game, since the Value made from it points
		// at it.
		const std::string& MarkType()
		{
			static const std::string type = std::format("{:s}Lock", Name());
			return type;
		}

		// Puts the stoppers on MCM's list and its row holder, once a list. The
		// list makes its holder once, so the list's mark stands for both.
		void Listen(Scaleform::GFx::Movie& a_movie, Value& a_list, Value& a_holder)
		{
			Value      has;
			const auto mark = Value(MarkType().c_str());
			if (a_list.Invoke("hasEventListener", &has, &mark, 1) && has.IsBoolean() && has.GetBoolean()) {
				return;
			}
			Value mouse;
			Value keys;
			Value marker;
			a_movie.CreateFunction(&mouse, &g_mouse);
			a_movie.CreateFunction(&keys, &g_keys);
			a_movie.CreateFunction(&marker, &g_marker);

			// The mouse in the capture phase, on its way down to a row. A key
			// at the list itself, and in the capture phase for a clip in it.
			auto heard = true;
			for (const auto* type : { "mouseDown", "click" }) {
				heard = a_holder.Invoke("addEventListener", std::array{ Value(type), mouse, Value(true), Value(FIRST) }) && heard;
			}
			for (const auto* type : { "keyDown", "keyUp" }) {
				for (const auto capture : { false, true }) {
					heard = a_list.Invoke("addEventListener", std::array{ Value(type), keys, Value(capture), Value(FIRST) }) && heard;
				}
			}
			a_list.Invoke("addEventListener", std::array{ mark, marker });
			if (!heard && !g_unheard.exchange(true)) {
				REX::WARN("MCM's settings list refused a listener, so {:s}'s locked pages may still take a click or a key. They keep their values all the same.",
					Name());
			}
		}
	}

	// -------------------------------------------------------------------
	// What the page asks
	// -------------------------------------------------------------------

	std::optional<bool> LockShows(std::string_view a_id)
	{
		if (!Settings::LockSwitch()) {
			return std::nullopt;
		}
		if (a_id == OPEN_ID) {
			return !Settings::Locked();
		}
		if (a_id == SHUT_ID) {
			return Settings::Locked();
		}
		return std::nullopt;
	}

	std::optional<std::string> LockText(std::string_view a_id)
	{
		if (!Settings::LockSwitch() || !a_id.starts_with(LOCK_ID)) {
			return std::nullopt;
		}
		const auto rest = a_id.substr(LOCK_ID.size());
		if (rest.empty()) {
			return Flash::HtmlEscaped(Text::MenuLock(Text::LockLine::kName));
		}
		if (rest == Text::MENU_HELP) {
			return Flash::HtmlEscaped(Text::MenuLock(Text::LockLine::kHelp));
		}
		if (rest == LINE) {
			return std::format("<font color=\"{:s}\">{:s}</font>", GREY, Flash::HtmlEscaped(Text::MenuLock(Text::LockLine::kLine)));
		}
		return std::nullopt;
	}

	void AddLock(Scaleform::GFx::Movie& a_movie, Scaleform::GFx::Value& a_plugin)
	{
		if (!Settings::LockSwitch() || !a_plugin.IsObject()) {
			return;
		}
		Value function;
		a_movie.CreateFunction(&function, &g_pressed);
		if (!a_plugin.SetMember(LOCK_ID, function) && !g_warned.exchange(true)) {
			REX::WARN("MCM's {:s} button could not be given its function, so it does nothing.", LOCK_ID);
		}
	}

	// A slider dragged on a locked page that got past the stoppers asks at
	// each step, and the page is drawn again at most once a frame.
	bool Refused(const Params& a_params, std::string_view a_key)
	{
		if (!Settings::Locked()) {
			return false;
		}
		const auto sent = a_params.argCount > 2 ? Shown(a_params.args[2]) : std::string{ "nothing" };
		REX::DEBUG("The MCM page's change of {:s} to {:s} is refused, as {:s}'s settings are locked.", a_key, sent, Name());
		RefreshSoon();
		Answer(a_params, false);
		return true;
	}

	void ShutLocked(Scaleform::GFx::Movie& a_movie)
	{
		if (!Settings::Locked()) {
			return;
		}
		auto menus = Menus(a_movie);
		if (!menus.IsObject()) {
			return;
		}
		auto list = SettingsList(menus);
		auto holder = list.IsObject() ? RowHolder(list) : Value{};
		if (!holder.IsObject()) {
			return;
		}
		Listen(a_movie, list, holder);
		KeepSelectionDrawn(menus, list);

		// Only the plugin writes the holder's alpha, so it is read first and
		// written only when it differs.
		const auto locked = LockedPageOpen(menus);
		if (!locked && !g_dimmed.load()) {
			return;
		}
		const auto want = locked ? DIMMED : SHOWN;
		if (std::abs(Flash::Number(holder, "alpha"sv, SHOWN) - want) > 0.01 && Flash::Set(holder, "alpha"sv, Value(want))) {
			Trace::Line("menu", "MCM's rows {:s}, as {:s}'s locked page {:s}", locked ? "dim" : "show again", Name(), locked ? "is open" : "is closed");
		}
		g_dimmed.store(locked);
	}
}
