#include "UI/BoxAsked.h"

#include "hxef/Flash.h"
#include "hxef/Movies.h"
#include "hxef/Trace.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <format>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// What the plugin's box does in the message box movie: the button it starts
// on, a guard that lets a press answer it only once it is drawn, its
// background kept solid under a message box mod, and the room its rows have,
// all by 1 frame listener.
namespace hxef::Box
{
	namespace
	{
		using Scaleform::GFx::Value;

		// -------------------------------------------------------------------
		// The button a box starts on
		// -------------------------------------------------------------------

		// A read that fails gives NaN, which matches no button.
		constexpr double UNREAD = std::numeric_limits<double>::quiet_NaN();

		// The list's own number for no button, which its scroll arrows also
		// leave. From there Down highlights the first button and Up nothing.
		constexpr double NO_SELECTION = -1.0;

		// The message box's list of buttons, at vanilla's place.
		constexpr auto LIST = "List_mc"sv;

		// Puts the highlight on a_asked's starting button, or takes it off for
		// NO_ROW, once the movie shows the box with its buttons, which puts it
		// on the first. Tried on that 1 frame only, so a player who goes back
		// to the first keeps it. True once tried.
		bool MoveHighlight(RE::MessageBoxMenu& a_menu, const Asked& a_asked)
		{
			auto       list = Flash::Member(a_menu.menuObj, LIST);
			const auto rows = Flash::Member(list, "entryList"sv);
			if (!Flash::Bool(a_menu.menuObj, "visible"sv) || !rows.IsArray() || rows.GetArraySize() != a_asked.buttons) {
				return false;
			}
			const auto none = a_asked.start == NO_ROW;
			const auto to = none ? NO_SELECTION : static_cast<double>(a_asked.start);
			if (Flash::Number(list, "selectedIndex"sv, UNREAD) != 0.0 || !Flash::Set(list, "selectedIndex"sv, Value(to)) ||
				Flash::Number(list, "selectedIndex"sv, UNREAD) != to) {
				Trace::Line("menu", "{:s}'s box {:d} keeps its highlight on its first row", Name(), a_asked.number);
				return true;
			}
			if (none) {
				Trace::Line("menu", "{:s}'s box {:d} took its highlight off every row", Name(), a_asked.number);
			} else {
				Trace::Line("menu", "{:s}'s box {:d} put its highlight on row {:d}", Name(), a_asked.number, a_asked.start);
			}
			return true;
		}

		// -------------------------------------------------------------------
		// Presses before the plugin's box is drawn
		// -------------------------------------------------------------------

		// The movie answers its box by calling this function of its code
		// object by name, on a click, on Enter and on a message box mod's own
		// keys. The guard takes that name and keeps the function it found
		// under a name of the plugin's own.
		constexpr auto CODE_OBJECT = "BGSCodeObj"sv;
		constexpr auto PRESS = "onButtonPress"sv;

		// The name the guard keeps the function it found under, 1 per plugin,
		// such as CSFT_onButtonPress. A plugin of the library or another mod
		// that guards the same way may have put its own guard there first, so
		// each guard hands on to what it found and they chain in any load
		// order. Built once, the first time a box needs it.
		const std::string& KeptPress()
		{
			static const std::string name = std::format("{:s}_onButtonPress", Name());
			return name;
		}

		// Answers the plugin's box only once the box has been drawn. No hand
		// can press a box it never saw, so a press before that was meant for
		// what opened the box. A message box mod can answer a key as it is
		// let go, so the Enter or gamepad A that pressed a button which asks
		// would land on the box it just opened. Every other box, and every
		// press on a drawn box, goes on to what the guard found as before.
		// Tab and Escape on the plugin's box do not come through here, so they
		// still close a box that is never drawn.
		class PressGuard final : public Scaleform::GFx::FunctionHandler
		{
		public:
			void Call(const Params& a_params) override
			{
				// The guard lives only in the message box movie, which the
				// menu owns, so the menu is there whenever the movie calls it.
				const auto* ui = RE::UI::GetSingleton();
				const auto  menu = ui ? ui->GetMenu<RE::MessageBoxMenu>() : nullptr;
				if (!menu || menu->uiMovie.get() != a_params.movie) {
					return;
				}
				const auto* message = menu->GetRuntimeData().currentMessage;
				const auto  asked = message ? Find(message->callback.get()) : std::nullopt;
				if (asked && !asked->drawn) {
					const auto* row = a_params.argCount > 0 ? a_params.args : nullptr;
					Trace::Line("menu", "{:s}'s box {:d} drops a press on row {:s} made before the box was drawn", Name(), asked->number,
						row && Flash::IsAnyNumber(*row) ? std::format("{:.0f}", Flash::AsNumber(*row)) : std::string{ "(none)" });
					return;
				}
				auto code = Flash::Member(menu->menuObj, CODE_OBJECT);
				if (code.IsObject()) {
					code.Invoke(KeptPress().c_str(), a_params.retVal, a_params.args, a_params.argCount);
				}
			}
		};

		// Lives as long as the plugin, see Flash.h.
		PressGuard g_pressGuard;

		// The movie that refused the guard, so that is said once. Only the
		// message box's own thread comes here.
		const Scaleform::GFx::Movie* g_unguarded = nullptr;

		// Puts the guard in the place of the function it finds, once per
		// movie.
		void Guard(RE::MessageBoxMenu& a_menu, Scaleform::GFx::Movie& a_movie)
		{
			auto code = Flash::Member(a_menu.menuObj, CODE_OBJECT);
			if (!code.IsObject() || code.HasMember(KeptPress()) || &a_movie == g_unguarded) {
				return;
			}
			const auto press = Flash::Member(code, PRESS);
			if (press.IsUndefined()) {
				return;
			}
			Value guard;
			a_movie.CreateFunction(&guard, &g_pressGuard);
			if (!Flash::Set(code, KeptPress(), press) || !Flash::Set(code, PRESS, guard)) {
				g_unguarded = &a_movie;
				Trace::Line("menu", "The message box movie refused {:s}'s press guard, so a press made before {:s}'s box is drawn can answer it",
					Name(), Name());
				return;
			}
			Trace::Line("menu", "{:s} guards the message box movie's presses, so a press made before {:s}'s box is drawn answers nothing",
				Name(), Name());
		}

		// -------------------------------------------------------------------
		// Keeping the plugin's box solid
		// -------------------------------------------------------------------

		// Below this the message box mod draws a background see-through, in
		// the style's own colour.
		constexpr double SEE_THROUGH = 0.075;

		// How solid the plugin's box is drawn, the message box mod's own
		// default.
		constexpr double SOLID = 0.9;

		// A colour with its red, green and blue each at a tenth, rounded down,
		// as the message box mod darkens the fill of a solid box. A number that
		// is no colour counts as black.
		std::int32_t Darkened(double a_color)
		{
			const auto color = std::isfinite(a_color) ? static_cast<std::uint32_t>(std::clamp(a_color, 0.0, 16777215.0)) : 0u;
			const auto red = static_cast<std::uint32_t>(((color >> 16) & 0xFF) * (1.0 - 0.9));
			const auto green = static_cast<std::uint32_t>(((color >> 8) & 0xFF) * (1.0 - 0.9));
			const auto blue = static_cast<std::uint32_t>((color & 0xFF) * (1.0 - 0.9));
			return static_cast<std::int32_t>((red << 16) | (green << 8) | blue);
		}

		// -------------------------------------------------------------------
		// The room a row has
		// -------------------------------------------------------------------

		// Vanilla's row field, and the 2 px Flash keeps free on each side of
		// a field's text.
		constexpr double VANILLA_ROW_FIELD = 450.0;
		constexpr double GUTTERS = 4.0;

		// A row passes its field when its text is wider than the room by more
		// than SLACK, or when it wraps. A row of the plugin's may be a
		// paragraph, which a field counts as 2 lines while it draws 1.
		constexpr double SLACK = 1.0;
		constexpr double ROW_LINES = 2.0;

		// What RowRoom gives. The frame listener writes it on the message
		// box's thread and a box of the plugin's reads it before it goes up.
		std::atomic<double> g_rowRoom{ VANILLA_ROW_FIELD - GUTTERS };

		// A row's text field as the message box draws it.
		struct RowField
		{
			double width = 0.0;
			double textWidth = 0.0;
			double lines = 0.0;
		};

		// The text field of each row in the message box's list of buttons, all
		// those at the depth where the first is found, or none.
		std::vector<RowField> MessageRows(RE::MessageBoxMenu& a_menu)
		{
			// The rows sit in entry clips a level or 2 below the list, each a
			// text field, which is what holds an htmlText.
			auto               list = Flash::Member(a_menu.menuObj, LIST);
			std::vector<Value> level{ list };
			for (auto depth = 0; depth < 3 && !level.empty(); depth++) {
				std::vector<Value>    next;
				std::vector<RowField> out;
				for (auto& clip : level) {
					for (auto& child : Flash::Children(clip)) {
						const auto width = Flash::Number(child, "width"sv);
						if (Flash::Member(child, "htmlText"sv).IsString() && width > 0.0) {
							out.push_back({ width, Flash::Number(child, "textWidth"sv), Flash::Number(child, "numLines"sv) });
						}
						next.push_back(child);
					}
				}
				if (!out.empty()) {
					return out;
				}
				level = std::move(next);
			}
			return {};
		}

		// Narrows the room to a row field's when one of a_box's rows passes
		// its field, so the boxes after it take the short words, draw their
		// cells smaller or cut a name to fit. A message box mod that wraps a
		// row measures it by its first line, so a field after a wrap can be
		// narrower than the mod's real limit.
		void Fitted(std::uint64_t a_box, const std::vector<RowField>& a_rows)
		{
			Trace::Line("menu", "{:s}'s box {:d} draws its rows {:.0f} px wide", Name(), a_box, a_rows.front().width);
			for (const auto& row : a_rows) {
				const auto room = row.width - GUTTERS;
				if ((row.textWidth > room + SLACK || row.lines > ROW_LINES) && room < g_rowRoom) {
					g_rowRoom = room;
					Trace::Line("menu", "{:s}'s box {:d} has a row of {:.0f} px on {:.0f} lines that its field {:.0f} px wide cannot hold, so rows are laid for {:.0f} px from here",
						Name(), a_box, row.textWidth, row.lines, row.width, room);
				}
			}
		}

		// Called by the message box movie every frame. Only the plugin's own
		// box is looked at, so while the plugin has no box up or waiting, a
		// frame costs a check of an empty list. The press guard joins the
		// movie on the first frame the plugin has a box up or waiting. A box
		// with a starting button gets its highlight there first.
		//
		// The message box mod puts a background of its own in the vanilla
		// background's place and styles it as each box shows, a few frames
		// late for the first box of a session, while its settings load. So a
		// see-through background is made solid on whichever frame it is
		// found, as often as it comes back. The next box gets its own style
		// from the message box mod, which sets the background and its colour
		// again for every box.
		class FrameListener final : public Scaleform::GFx::FunctionHandler
		{
		public:
			void Call(const Params& a_params) override
			{
				if (!a_params.movie || !AnyAsked()) {
					return;
				}

				// The box on screen is the one the menu shows, and its
				// callback says whose it is. Fallout 4 frees an answered box
				// and clears or replaces this pointer in 1 step, on the thread
				// that moves the menus' movies on, so never while this runs.
				const auto* ui = RE::UI::GetSingleton();
				const auto  menu = ui ? ui->GetMenu<RE::MessageBoxMenu>() : nullptr;
				if (!menu || menu->uiMovie.get() != a_params.movie) {
					return;
				}
				Guard(*menu, *a_params.movie);
				if (!menu->GetRuntimeData().currentMessage) {
					return;
				}
				const auto* callback = menu->GetRuntimeData().currentMessage->callback.get();
				const auto  asked = Find(callback);

				// The first frame the box shows on. A hand needs many frames
				// to answer a box it sees, so its press, however quick, comes
				// after this and answers the box.
				if (asked && !asked->drawn && Flash::Opacity(menu->menuObj) > 0.0) {
					Drawn(callback);
				}
				if (asked && asked->start > 0 && MoveHighlight(*menu, *asked)) {
					StartAt(callback, 0, 0);
				}
				const auto number = asked ? std::optional{ asked->number } : std::nullopt;
				if (Given().boxRowRoom && number && *number != measured && Flash::Opacity(menu->menuObj) > 0.0) {
					if (const auto rows = MessageRows(*menu); !rows.empty()) {
						measured = *number;
						Fitted(*number, rows);
					}
				}
				if (!number || *number == refused) {
					return;
				}

				// The vanilla background has no style, and a style without
				// both numbers is not one this knows.
				auto       background = Flash::Member(menu->menuObj, "BGRect_mc"sv);
				auto       style = Flash::Member(background, "style"sv);
				const auto alpha = Flash::Member(style, "fBackgroundAlpha"sv);
				const auto color = Flash::Member(style, "iBackgroundColor"sv);
				if (!Flash::IsAnyNumber(alpha) || !Flash::IsAnyNumber(color)) {
					return;
				}

				// A background solid enough is left as it is. Said once the
				// box shows, since the first box of a session is hidden until
				// the message box mod has styled it.
				const auto was = Flash::AsNumber(alpha);
				if (!(was < SEE_THROUGH)) {
					if (*number != kept && *number != lifted && Flash::Opacity(menu->menuObj) > 0.0) {
						kept = *number;
						Trace::Line("menu", "{:s}'s box {:d} keeps its message box style's background at {:.2f}", Name(), *number, was);
					}
					return;
				}

				// The background is read back, so a style that keeps its own
				// number is never darkened twice.
				if (!Flash::Set(style, "iBackgroundColor"sv, Value(Darkened(Flash::AsNumber(color)))) ||
					!Flash::Set(style, "fBackgroundAlpha"sv, Value(SOLID)) ||
					!(Flash::Number(style, "fBackgroundAlpha"sv) >= SEE_THROUGH) ||
					!Flash::Call(background, "redraw")) {
					refused = *number;
					Trace::Line("menu", "{:s}'s box {:d} stays at {:.2f}, its message box style refused a solid background", Name(), *number, was);
					return;
				}
				if (*number != lifted) {
					lifted = *number;
					Trace::Line("menu", "{:s}'s box {:d} was see-through at {:.2f} in its message box style, so it is drawn at {:.2f}", Name(),
						*number, was, SOLID);
				}
			}

		private:
			// The last box each line was said for, the last box whose style
			// refused, and the last whose rows were measured, by number. Only
			// the message box's own thread comes here.
			std::uint64_t kept = 0;
			std::uint64_t lifted = 0;
			std::uint64_t refused = 0;
			std::uint64_t measured = 0;
		};

		// Lives as long as the plugin, see Flash.h.
		FrameListener g_frameListener;

		// What a message box movie with no frame listener costs, as the end of
		// its warning: the plugin's words, see Options::boxCost, else the
		// library's.
		std::string ListenerCost()
		{
			if (!Given().boxCost.empty()) {
				return std::string{ Given().boxCost };
			}
			return std::format("{:s}'s boxes start on their first button, and a message box mod can draw them see-through or answer them with the press that opened them",
				Name());
		}
	}

	double RowRoom()
	{
		return g_rowRoom;
	}

	// -------------------------------------------------------------------
	// Joining the message box movie
	// -------------------------------------------------------------------

	void OnMovieLoaded(Scaleform::GFx::Movie& a_movie, std::string_view a_file)
	{
		if (!Movies::IsMovie(a_file, "MessageBoxMenu.swf"sv)) {
			return;
		}

		// A movie loaded again has a stage of its own, so each gets 1 listener.
		switch (Flash::Listen(a_movie, g_frameListener)) {
		case Flash::Heard::kNoStage:
			REX::WARN("The message box has no stage to listen on, so {:s}.", ListenerCost());
			break;
		case Flash::Heard::kRefused:
			REX::WARN("The message box refused the frame listener, so {:s}.", ListenerCost());
			break;
		case Flash::Heard::kListening:
			break;
		}
	}
}
