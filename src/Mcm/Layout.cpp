#include "Mcm/Bridge.h"

#include "hxef/Flash.h"
#include "hxef/Log.h"
#include "hxef/Mcm.h"
#include "hxef/Settings.h"
#include "hxef/Trace.h"

#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <format>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// MCM draws its settings list in Multi-Line mode. There a row is as tall as
// its name wrapped 530 px wide, while a grey note's words are drawn 670 px
// wide, so a note leaves empty lines under it. And the last row that starts
// inside the list is drawn whole, however far it runs past the bottom, over
// the help line and the frame. In None mode a row is as tall as its words,
// and a row that does not fit is left out until a scroll makes it fit. So
// while one of the plugin's pages shows, the plugin puts the list in None
// mode, and back in Multi-Line once another page shows. Only a name would
// wrap differently, so a name on the plugin's pages must fit 1 line. And
// while MCM asks for a hide of Hides, such as whether the rows a Blocked
// rule makes moot show, the plugin keeps MCM's left list on the open page,
// see KeepOpenPage. While the plugin's master switch is off, its pages leave
// the left list, see HidePages. A plugin with no master switch never hides
// them. Once a refresh changed which rows of the plugin's page show, the
// list is filled again, so its scroll reaches the last row. RefreshMcm has
// MCM draw the page again.
//
// MCM's menu is a child of _root.Menu_mc, its list is configPanel_mc's
// configList_mc, and the list holds the shown page's entries in entryList.
// The left list of page names is HelpPanel_mc's HelpList_mc.
// Nothing is kept past a frame, since the movie can be gone by the next one.
namespace hxef::Mcm
{
	using Scaleform::GFx::Value;

	// MCM's menu, from the last child of a_menus, _root.Menu_mc, back,
	// since MCM adds its menu last. A value that is no object while MCM is
	// not open.
	Value McmMenu(Value& a_menus)
	{
		const auto children = static_cast<std::int32_t>(Flash::Number(a_menus, "numChildren"sv));
		for (auto i = children - 1; i >= 0; i--) {
			auto child = Flash::ChildAt(a_menus, static_cast<std::uint32_t>(i));
			if (child.IsObject() && child.HasMember("configPanel_mc"sv)) {
				return child;
			}
		}
		return {};
	}

	// MCM's settings list, a value that is no object while MCM is not open.
	Value SettingsList(Value& a_menus)
	{
		auto list = Flash::Member(Flash::Member(McmMenu(a_menus), "configPanel_mc"sv), "configList_mc"sv);
		return list.IsObject() ? list : Value{};
	}

	// The left list of page names in a_mcm, MCM's menu, a value that is no
	// object while MCM is not open.
	Value LeftList(const Value& a_mcm)
	{
		return Flash::Member(Flash::Member(a_mcm, "HelpPanel_mc"sv), "HelpList_mc"sv);
	}

	// The left list's entry at a_at, a value that is no object past its
	// ends.
	Value PageAt(const Value& a_pages, double a_at)
	{
		Value at;
		if (a_at >= 0.0 && a_at < static_cast<double>(a_pages.GetArraySize())) {
			a_pages.GetElement(static_cast<std::uint32_t>(a_at), &at);
		}
		return at;
	}

	namespace
	{
		constexpr const char* MULTI_LINE = "Multi-Line";
		constexpr const char* NONE = "None";

		// Set while the plugin has the list in None mode, so another page
		// gets Multi-Line back and a list the plugin never changed is left
		// alone.
		std::atomic<bool> g_changed{ false };

		// Set once a member the plugin needs is missing, which is said once,
		// and from then on the plugin leaves the list alone.
		std::atomic<bool> g_missing{ false };

		// The row filter of the plugin's page at the last frame, NaN while
		// another page shows. MCM's own filter starts at -1, so -1 is no mark.
		std::atomic<double> g_filter{ std::numeric_limits<double>::quiet_NaN() };

		// A left list entry for the trace, as Saving of CSFT.
		std::string PageName(const Value& a_page)
		{
			return a_page.IsObject() ? Flash::String(a_page, "text"sv) + " of " + Flash::String(a_page, "modName"sv) : "(none)";
		}

		// The first member of the list the plugin needs that it lacks,
		// nullptr when it has all 3.
		const char* Missing(const Value& a_list, Value& a_entries, Value& a_mode)
		{
			Value invalidate;
			if (!a_list.GetMember("entryList"sv, &a_entries) || !a_entries.IsArray()) {
				return "entryList";
			}
			if (!a_list.GetMember("textOption"sv, &a_mode) || !a_mode.IsString() || !a_mode.GetString()) {
				return "textOption";
			}
			if (!a_list.GetMember("InvalidateData"sv, &invalidate) || invalidate.IsUndefined()) {
				return "InvalidateData";
			}
			return nullptr;
		}

		// Whether a_entries are one of the plugin's pages. MCM puts
		// config.json's modName on every entry of each page.
		bool IsPluginPage(const Value& a_entries)
		{
			Value first;
			Value mod;
			return a_entries.GetArraySize() > 0 && a_entries.GetElement(0, &first) && first.IsObject() &&
			       first.GetMember("modName"sv, &mod) && mod.IsString() && mod.GetString() && std::string_view{ mod.GetString() } == Name();
		}

		// The owner the plugin's pages take while its master switch is off,
		// "<name>|off". A mod's name is its folder's, which never holds a |, so
		// no open mod matches it. Made once, so it and Options::name each end
		// in a 0 for a Value and live as long as the game.
		const std::string& OffOwner()
		{
			static const std::string owner = std::format("{:s}|off", Name());
			return owner;
		}

		// The left list as the plugin last wrote it, -1 when it has not yet,
		// and the place of the first of the plugin's pages in it, -1 for none.
		// Set once a member is missing, which is said once, and then the pages
		// stay.
		std::atomic<std::int64_t> g_pagesLength{ -1 };
		std::atomic<std::int64_t> g_firstPage{ -1 };
		std::atomic<bool>         g_pagesOn{ true };
		std::atomic<bool>         g_pagesMissing{ false };

		// Hides the plugin's pages in MCM's left list while its master switch
		// is off, and shows them again once it is on. The list shows a page
		// only while its ownerModName is the open mod's modName
		// (ListFiltererEx.as, EntryMatchesFilter), and the plugin's own entry
		// has no ownerModName, so it stays. MCM filters the list again on
		// InvalidateData, as it does itself after it changes the open mod
		// (MCM_Menu.as, onListItemPress), and reads ownerModName elsewhere only
		// while it loads the configs (decodeJSON, onAllModsLoad). It walks the
		// list only when the switch or the list's length changed, or when the
		// entry where the plugin last found its first page lacks the owner it
		// wants, as in a list MCM built again at the same length. So a list MCM
		// builds while the plugin is off hides the pages before a player can
		// open them. numPages is left alone, since MCM's page index counts on
		// it. A plugin with no master switch never walks the list.
		void HidePages(Value& a_menus)
		{
			if (!Settings::MasterSwitch()) {
				return;
			}
			auto left = LeftList(McmMenu(a_menus));
			auto pages = Flash::Member(left, "entryList"sv);
			if (g_pagesMissing.load() || !pages.IsArray()) {
				g_pagesLength.store(-1);
				return;
			}
			const auto             on = Settings::MasterOn();
			const std::string_view owner = on ? std::string_view{ Given().name } : std::string_view{ OffOwner() };
			const auto             length = static_cast<std::int64_t>(pages.GetArraySize());
			const auto             first = PageAt(pages, static_cast<double>(g_firstPage.load()));
			const auto             kept = g_firstPage.load() < 0 || (first.IsObject() && Flash::String(first, "ownerModName"sv) == owner);
			if (g_pagesLength.load() == length && g_pagesOn.load() == on && kept) {
				return;
			}
			g_pagesLength.store(length);
			g_pagesOn.store(on);
			g_firstPage.store(-1);

			// The plugin's entries, and those of them that carry an owner, its
			// pages.
			auto               ours = 0;
			std::vector<Value> owned;
			for (std::uint32_t i = 0; i < pages.GetArraySize(); i++) {
				Value page;
				if (pages.GetElement(i, &page) && page.IsObject() && Flash::String(page, "modName"sv) == Name()) {
					ours++;
					if (page.HasMember("ownerModName"sv)) {
						if (owned.empty()) {
							g_firstPage.store(i);
						}
						owned.push_back(page);
					}
				}
			}
			if (ours == 0) {
				return;
			}
			// MCM puts the plugin's entry and all its pages in the list at
			// once, so an entry with no owned page means MCM no longer works
			// this way.
			const char* missing = nullptr;
			if (owned.empty()) {
				missing = "ownerModName";
			} else if (Flash::Member(left, "InvalidateData"sv).IsUndefined()) {
				missing = "InvalidateData";
			}
			if (missing) {
				Log::WarnOnce(g_pagesMissing, "MCM's page list has no {:s}, so {:s}'s pages stay listed while {:s} is off.", missing, Name(), Name());
				return;
			}

			auto moved = 0;
			for (auto& page : owned) {
				if (Flash::String(page, "ownerModName"sv) != owner && Flash::Set(page, "ownerModName"sv, Value(owner.data()))) {
					moved++;
				}
			}
			if (moved > 0) {
				Flash::Call(left, "InvalidateData");
				Trace::Line("menu", "MCM's left list {:s} {:d} of {:s}'s pages, as {:s} is {:s}", on ? "shows" : "hides", moved, Name(),
					Settings::MasterSwitch()->key, on ? "on" : "off");
			}
		}
	}

	void Layout(Scaleform::GFx::Movie& a_movie)
	{
		Value menus;
		const auto found = a_movie.GetVariable(&menus, "_root.Menu_mc") && menus.IsObject();
		HidePages(menus);
		if (g_missing.load() || !found) {
			return;
		}
		auto list = SettingsList(menus);
		if (!list.IsObject()) {
			return;
		}

		Value entries;
		Value mode;
		if (const auto* missing = Missing(list, entries, mode)) {
			Log::WarnOnce(g_missing, "MCM's settings list has no {:s}, so {:s}'s page keeps MCM's own layout.", missing, Name());
			return;
		}

		// MCM lays its rows out again once the mode changed.
		//
		// MCM works out how far its list scrolls only when it fills the list
		// (InvalidateData). A row with refreshMenu filters the rows again, but
		// the filter tells only itself of the change, so the list never hears
		// it (BSScrollingList.as listens on the list for onFilterChange). So a
		// page that grew past 1 screen after it opened could not scroll to
		// its last rows, and one that shrank kept an empty row at its end.
		// When the row filter of the plugin's page changed, the list is
		// filled again too, as a page open fills it.
		const std::string_view now{ mode.GetString() };
		auto                   redraw = false;
		if (IsPluginPage(entries)) {
			if (now == MULTI_LINE) {
				list.SetMember("textOption"sv, Value(NONE));
				g_changed.store(true);
				redraw = true;
			}
			if (PluginPageWork(entries)) {
				redraw = true;
			}
			if (PresetPageWork(entries)) {
				redraw = true;
			}
			const auto filter = Flash::Number(Flash::Member(list, "filterer"sv), "itemFilter"sv, std::numeric_limits<double>::quiet_NaN());
			const auto before = g_filter.exchange(filter);
			if (!std::isnan(before) && !std::isnan(filter) && before != filter) {
				Trace::Line("menu", "MCM's row filter on {:s}'s page went from {:g} to {:g}, so the list works out its scroll again", Name(), before, filter);
				redraw = true;
			}
		} else {
			g_filter.store(std::numeric_limits<double>::quiet_NaN());
			if (g_changed.load() && now == NONE) {
				list.SetMember("textOption"sv, Value(MULTI_LINE));
				g_changed.store(false);
				redraw = true;
			}
		}
		if (redraw) {
			list.Invoke("InvalidateData");
		}
	}

	// MCM refreshes the page after a row with refreshMenu changed
	// (RefreshMCM_internal) and takes the page's row filter from the left
	// list's highlight, not from the open page. The left list moves its
	// highlight on every mouse over, so a hand that crossed another page's
	// name on its way to a row gave the open page that page's filter, and
	// the row hid. In that refresh MCM reads every value of every page, each
	// hide of Hides among them, before it reads the filter, so here the
	// highlight goes back on the open page, as MCM itself does when the right
	// shoulder button moves into the settings list. The first hide asked puts
	// it back and the others find it there. Only on the plugin's pages, and
	// not while MCM builds its pages, when the highlight is below 0.
	//
	// A press on a page name opens the page the highlight is on when the click
	// comes, and the hover that moved it there can come a frame before the
	// refresh and the click a frame after. So the highlight goes back for the
	// refresh, and at the next frame the page name still under the pointer
	// gets it again, so a press there opens that page.
	namespace
	{
		// The left list's entry the highlight was put back from while the
		// pointer was on it, -1 for none. Only the main or pause menu's
		// movie thread reads and writes it.
		std::atomic<double> g_hovered{ -1.0 };

		// Whether the pointer is on the clip that draws the left list's entry
		// a_page, tested as the list itself tests it in SetFocusUnderMouse.
		// False for an entry not on screen.
		bool PointerOn(Value& a_left, const Value& a_page)
		{
			const auto clipIndex = Flash::Number(a_page, "clipIndex"sv, -1.0);
			const auto shown = Flash::Number(a_left, "itemsShown"sv, 0.0);
			if (!(clipIndex >= 0.0 && clipIndex < shown)) {
				return false;
			}
			Value      clip;
			const auto index = Value(static_cast<std::uint32_t>(clipIndex));
			const auto stage = Flash::Member(a_left, "stage"sv);
			if (!a_left.Invoke("GetClipByIndex", &clip, &index, 1) || !clip.IsDisplayObject() || !stage.IsObject()) {
				return false;
			}
			const std::array at{ Value(Flash::Number(stage, "mouseX"sv)), Value(Flash::Number(stage, "mouseY"sv)), Value(false) };
			Value            hit;
			return clip.Invoke("hitTestPoint", &hit, at.data(), at.size()) && hit.IsBoolean() && hit.GetBoolean();
		}

		// Where the left list's highlight was, where the open page is, and
		// whether the highlight went back there.
		struct Highlight
		{
			Value  pages;
			double lit = -1.0;
			double page = -1.0;
			bool   back = false;
		};

		// Whether a_page, an entry of the left list, is one of the plugin's
		// pages.
		bool IsOurEntry(const Value& a_page)
		{
			return a_page.IsObject() && Flash::String(a_page, "modName"sv) == Name();
		}

		// Puts the highlight back on the open page when that is one of the
		// plugin's, see KeepOpenPage, and notes the lit page name for
		// GiveHoverBack while the pointer is on it. Nothing while MCM is not
		// open.
		std::optional<Highlight> PutBack(const Value& a_mcm)
		{
			auto       left = LeftList(a_mcm);
			const auto pages = Flash::Member(left, "entryList"sv);
			if (!pages.IsArray()) {
				return std::nullopt;
			}
			const auto page = Flash::Number(a_mcm, "selectedPage"sv, -1.0);
			const auto lit = Flash::Number(left, "selectedIndex"sv, -1.0);
			const auto ours = IsOurEntry(PageAt(pages, page));
			const auto hovered = lit >= 0.0 && lit != page && ours && PointerOn(left, PageAt(pages, lit));
			const auto back = lit >= 0.0 && lit != page && ours && Flash::Set(left, "selectedIndex"sv, Value(page));
			if (back && hovered) {
				g_hovered.store(lit);
			}
			return Highlight{ pages, lit, page, back };
		}
	}

	void KeepOpenPage(Scaleform::GFx::Movie* a_movie, std::string_view a_id)
	{
		Value menus;
		if (!a_movie || !a_movie->GetVariable(&menus, "_root.Menu_mc") || !menus.IsObject()) {
			return;
		}
		if (const auto put = PutBack(McmMenu(menus))) {
			Trace::Line("menu", "MCM asks for {:s} with the left list's highlight on {:g} ({:s}) and the open page {:g} ({:s}), put back {:s}",
				a_id, put->lit, PageName(PageAt(put->pages, put->lit)), put->page, PageName(PageAt(put->pages, put->page)), put->back ? "yes" : "no");
		}
	}

	// The row is found by the id config.json gives it, as MCM keeps it on
	// the entry. The trace line names the words, so a bug report shows what
	// the row read when.
	bool RowText(Value& a_entries, std::string_view a_id, std::string_view a_html)
	{
		const auto count = a_entries.GetArraySize();
		for (std::uint32_t i = 0; i < count; i++) {
			Value entry;
			Value id;
			if (!a_entries.GetElement(i, &entry) || !entry.IsObject() || !entry.GetMember("id"sv, &id) || !id.IsString() || !id.GetString() ||
				id.GetString() != a_id) {
				continue;
			}
			if (Flash::String(entry, "text"sv) == a_html) {
				return false;
			}
			entry.SetMember("text"sv, Value(a_html));
			Trace::Line("menu", "MCM row {:s} now reads {:s}", a_id, a_html);
			return true;
		}
		return false;
	}

	// MCM's own refresh, RefreshMCM, takes the page's row filter from the
	// highlight too, so it goes back first.
	void RefreshMcm(Scaleform::GFx::Movie& a_movie)
	{
		Value menus;
		if (!a_movie.GetVariable(&menus, "_root.Menu_mc") || !menus.IsObject()) {
			return;
		}
		auto mcm = McmMenu(menus);
		if (!mcm.IsObject()) {
			return;
		}
		const auto put = PutBack(mcm);
		const auto done = mcm.Invoke("RefreshMCM");
		Trace::Line("menu", "{:s} has MCM refresh the page {:g} ({:s}), highlight put back {:s}, {:s}", Name(), put ? put->page : -1.0,
			put ? PageName(PageAt(put->pages, put->page)) : std::string{ "(none)" }, put && put->back ? "yes" : "no", done ? "done" : "refused");
	}

	void GiveHoverBack(Scaleform::GFx::Movie& a_movie)
	{
		const auto hovered = g_hovered.exchange(-1.0);
		Value      menus;
		if (hovered < 0.0 || !a_movie.GetVariable(&menus, "_root.Menu_mc") || !menus.IsObject()) {
			return;
		}
		const auto mcm = McmMenu(menus);
		auto       left = LeftList(mcm);
		const auto pages = Flash::Member(left, "entryList"sv);
		const auto page = Flash::Number(mcm, "selectedPage"sv, -1.0);
		// Only while the highlight is still where the put back left it, on
		// a page of the plugin's.
		if (!pages.IsArray() || Flash::Number(left, "selectedIndex"sv, -1.0) != page || !IsOurEntry(PageAt(pages, page)) ||
			!PointerOn(left, PageAt(pages, hovered))) {
			return;
		}
		if (Flash::Set(left, "selectedIndex"sv, Value(hovered))) {
			Trace::Line("menu", "MCM's left list highlight given back to {:g} ({:s}) after the refresh, the pointer still on it", hovered, PageName(PageAt(pages, hovered)));
		}
	}
}
