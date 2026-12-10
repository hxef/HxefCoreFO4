#include "Patch/MenuWait.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

// A wait ends in a cut only once its menu opened and closed with no call
// reaching the plugin's hook, so the menus' opens and closes are counted. The
// game sends a menu's open once the menu has handled the message that opens
// it, and its close once the menu has left the screen, so every call 1 use of
// the menu makes comes before that use's close. A menu already open that is
// shown again sends neither.
//
// The sink counts on the thread that runs the menus and a recheck reads the
// counts on its own thread, so the counts are atomic.
namespace hxef::Patch
{
	namespace
	{
		// The opens and closes of 1 menu, in the order of WaitMenus.
		struct Menu
		{
			std::atomic<std::uint32_t> opens{ 0 };
			std::atomic<std::uint32_t> closes{ 0 };
		};

		// The most menus counted, see WaitMenus.
		constexpr std::size_t MAX_MENUS = 8;

		std::array<Menu, MAX_MENUS> g_menus{};

		// The menus the plugin lists, the first MAX_MENUS of them.
		std::span<const WaitMenu> Menus()
		{
			const auto menus = WaitMenus();
			return menus.first(std::min(menus.size(), MAX_MENUS));
		}

		// 1 wait for each place the plugin lists, made the first time a
		// recheck asks, under the ledger's lock. A place whose menu Menus
		// lacks never waits, see CountMenus.
		std::vector<MenuWait>& Waits()
		{
			static std::vector<MenuWait> waits = [] {
				std::vector<MenuWait> made;
				for (const auto& place : WaitPlaces()) {
					if (place.menu < Menus().size()) {
						made.push_back(MenuWait{ place.what, place.menu });
					}
				}
				return made;
			}();
			return waits;
		}

		class Sink : public RE::BSTEventSink<RE::MenuOpenCloseEvent>
		{
		public:
			F4_HEAP_REDEFINE_NEW(Sink);

		private:
			RE::BSEventNotifyControl ProcessEvent(const RE::MenuOpenCloseEvent& a_event, RE::BSTEventSource<RE::MenuOpenCloseEvent>*) override
			{
				const auto menus = Menus();
				for (std::size_t i = 0; i < menus.size(); i++) {
					if (a_event.menuName == menus[i].name) {
						auto& menu = g_menus[i];
						(a_event.opening ? menu.opens : menu.closes).fetch_add(1, std::memory_order_release);
						break;
					}
				}
				return RE::BSEventNotifyControl::kContinue;
			}
		};
	}

	MenuWait* MenuWaitOf(const Place& a_place)
	{
		auto&      waits = Waits();
		const auto it = std::ranges::find(waits, std::string_view{ a_place.what }, &MenuWait::what);
		return it != waits.end() ? &*it : nullptr;
	}

	MenuWait* WaitingOf(const Place& a_place)
	{
		auto* wait = MenuWaitOf(a_place);
		return wait && wait->due != 0 ? wait : nullptr;
	}

	// A menu open at this moment does not count, as its close comes before
	// the one due.
	void Wait(MenuWait& a_wait, std::vector<Owner> a_line, bool a_unread)
	{
		a_wait.due = g_menus[a_wait.menu].opens.load(std::memory_order_acquire) + 1;
		a_wait.unread = a_unread;
		a_wait.line = std::move(a_line);
	}

	std::vector<Owner> Done(MenuWait& a_wait)
	{
		a_wait.due = 0;
		a_wait.unread = false;
		return std::exchange(a_wait.line, {});
	}

	bool MenuUsed(const MenuWait& a_wait)
	{
		return g_menus[a_wait.menu].closes.load(std::memory_order_acquire) >= a_wait.due;
	}

	std::string_view MenuWords(const MenuWait& a_wait)
	{
		return Menus()[a_wait.menu].words;
	}

	// UI lasts as long as the game. The first recheck comes as the main menu
	// shows or every file has loaded, before any of the menus can open. A
	// place of WaitPlaces whose menu is not counted gets an error line here,
	// once, outside the ledger's lock. With no menu to count no sink is made,
	// so a menu's open or close costs nothing.
	void CountMenus()
	{
		static std::atomic<bool> registered{ false };
		auto*                    ui = RE::UI::GetSingleton();
		if (!ui || registered.exchange(true)) {
			return;
		}
		for (const auto& place : WaitPlaces()) {
			if (place.menu >= Menus().size()) {
				REX::ERROR("{:s} names menu {:d}, which {:s} does not count, so it never waits for a menu.", place.what, place.menu, Name());
			}
		}
		if (Menus().empty()) {
			return;
		}
		ui->RegisterSink<RE::MenuOpenCloseEvent>(new Sink());
	}
}
