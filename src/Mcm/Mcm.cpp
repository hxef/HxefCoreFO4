#include "hxef/Mcm.h"

#include "Mcm/Bridge.h"
#include "hxef/Events.h"
#include "hxef/Flash.h"
#include "hxef/Log.h"
#include "hxef/Movies.h"
#include "hxef/Patch/Patch.h"
#include "hxef/Presets.h"
#include "hxef/Settings.h"
#include "hxef/Trace.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <iterator>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <span>
#include <utility>
#include <variant>
#include <vector>

namespace hxef::Mcm
{
	namespace
	{
		using Scaleform::GFx::Value;

		// How long a change stands before it is written and logged, so a
		// dragged slider is 1 write and 1 change line, not 1 for each step it
		// passes.
		constexpr auto WAIT = std::chrono::milliseconds{ 500 };

		// -------------------------------------------------------------------
		// Changes the custom ini does not have yet
		// -------------------------------------------------------------------

		struct Change
		{
			std::string           section;
			std::string           key;
			std::string           before;
			std::string           now;
			std::string           fallback;  // the value at which the key's line goes from the file
			std::filesystem::path file;      // for a plugin with presets, the custom ini or the picked preset's, see Presets::Target
		};

		// Noted by the page and taken by the frame listener.
		std::mutex          g_owedLock;
		std::vector<Change> g_owed;

		// When the last change still owed was made, never when none is.
		Events::Stamp g_changedAt;

		// Held while owed changes are written, so a WriteOwed waits for a
		// write the frame listener began and never lands before it.
		std::mutex g_writeLock;

		// Set when the page has to be drawn again, and spent by the frame
		// listener.
		std::atomic<bool> g_refresh{ false };

		bool Due()
		{
			return g_changedAt.Over(WAIT);
		}

		// Writes every change owed into the custom ini, or where
		// PluginDestination says, or for a plugin with presets into the file
		// the pick gave it as it was made, and logs a line for each, then the
		// Settings line, and the summary when a change made it read
		// differently. Returns how many it wrote.
		std::size_t Write()
		{
			const std::scoped_lock w{ g_writeLock };
			std::vector<Change>    owed;
			{
				const std::scoped_lock l{ g_owedLock };
				owed.swap(g_owed);
				g_changedAt.Forget();
			}

			std::size_t written = 0;
			for (const auto& [section, key, before, now, fallback, presetFile] : owed) {
				// Changed and changed back.
				if (before == now) {
					continue;
				}
				written++;
				Settings::LogChange(key, before, now, "from the MCM page");
				// Back at the fallback, the key's line goes, so each file holds
				// only what the player changed. A preset's file that is not
				// there yet starts from Presets::NewText, and a first change
				// or the last one undone adds or takes away the pick's
				// (Custom), so the page draws again.
				if (Given().presets) {
					const auto saved = now == fallback ?
					                       Settings::Drop(section, key, presetFile, Presets::NewText(presetFile, true), Presets::Stands(presetFile)) :
					                       Settings::Keep(section, key, now, presetFile, Presets::NewText(presetFile));
					if (!saved) {
						REX::WARN("{:s} stays {:s} only until the game restarts.", key, now);
					}
					if (Presets::Wrote(presetFile) || PluginWrote(presetFile)) {
						g_refresh.store(true);
					}
					continue;
				}
				// Back at the fallback, the key's line goes, so the file holds
				// only what the player changed. A file of the plugin's own that
				// is not there yet starts from what the plugin says.
				const auto                   there = PluginDestination(section, key, fallback);
				const std::filesystem::path& file = there ? there->file : Settings::UserFile();
				bool                         saved = false;
				if (!there) {
					saved = now == fallback ? Settings::Drop(section, key) : Settings::Keep(section, key, now);
				} else if (now == there->fallback) {
					saved = Settings::Drop(section, key, file, there->firstDrop, there->stands);
				} else {
					saved = Settings::Keep(section, key, now, file, there->first);
				}
				if (!saved) {
					REX::WARN("{:s} stays {:s} only until the game restarts.", key, now);
				}
				if (PluginWrote(file)) {
					g_refresh.store(true);
				}
			}
			if (written > 0) {
				Settings::ReportLine(false);
			}
			return written;
		}

		// -------------------------------------------------------------------
		// The plugin's functions on root.mcm
		// -------------------------------------------------------------------

		// The start of every line of text config.json asks the plugin for,
		// "<name>|". Made once, after Run kept the name.
		const std::string& LineStart()
		{
			static const std::string start = std::format("{:s}|", Name());
			return start;
		}

		// The members of root.mcm the plugin answers for, in the order of
		// MEMBERS. The last 3 only while Options::mcmTexts is on, see
		// WrapCount.
		enum class Member : std::uint32_t
		{
			kGetModSettingBool,
			kGetModSettingInt,
			kGetModSettingFloat,
			kSetModSettingBool,
			kSetModSettingInt,
			kSetModSettingFloat,
			kGetFullName,
			kGetModSettingString,
			kSetModSettingString,
			kGetListFromForm,
			kTotal,
		};

		struct Wrapped
		{
			const char* name;
			bool        line;  // asked as "<name>|<id>", not as "<name>" and the id
			void (*answer)(const Params& a_params, std::string_view a_id);
		};

		constexpr Wrapped MEMBERS[]{
			{ "GetModSettingBool", false, GetBool },
			{ "GetModSettingInt", false, GetInt },
			{ "GetModSettingFloat", false, GetFloat },
			{ "SetModSettingBool", false, SetBool },
			{ "SetModSettingInt", false, SetInt },
			{ "SetModSettingFloat", false, SetFloat },
			{ "GetFullName", true, GetFullName },
			{ "GetModSettingString", false, GetString },
			{ "SetModSettingString", false, SetString },
			{ "GetListFromForm", true, GetList },
		};
		static_assert(std::size(MEMBERS) == std::to_underlying(Member::kTotal));

		// How many of MEMBERS Wrap moves: every one for a plugin with text
		// fields or lists of its own or with presets, else the 7 before
		// GetModSettingString, so MCM keeps its own 3 for every row.
		std::uint32_t WrapCount()
		{
			return Given().mcmTexts || Given().presets ? std::to_underlying(Member::kTotal) : std::to_underlying(Member::kGetModSettingString);
		}

		// Where Wrap keeps MCM's own function, or the one another plugin of
		// the library put there before.
		std::string Moved(const char* a_name)
		{
			return std::format("{:s}_{:s}", Name(), a_name);
		}

		// The id of a call for the plugin, or nothing for a call for another
		// mod.
		std::optional<std::string_view> IdOf(const Params& a_params, bool a_line)
		{
			const auto text = [&a_params](std::uint32_t a_index) -> std::optional<std::string_view> {
				if (a_index >= a_params.argCount || !a_params.args[a_index].IsString() || !a_params.args[a_index].GetString()) {
					return std::nullopt;
				}
				return std::string_view{ a_params.args[a_index].GetString() };
			};
			if (a_line) {
				const auto id = text(0);
				return id && id->starts_with(LineStart()) ? std::optional{ id->substr(LineStart().size()) } : std::nullopt;
			}
			const auto mod = text(0);
			return mod && *mod == Name() ? text(1) : std::nullopt;
		}

		// Hands a call for another mod to MCM's own function. The call comes
		// with root.mcm as self, which is where Wrap kept it.
		void Forward(const Params& a_params, const char* a_name)
		{
			const auto original = Moved(a_name);
			Value      mcm;
			if (a_params.self && a_params.self->IsObject() && a_params.self->HasMember(original)) {
				mcm = *a_params.self;
			} else if (!a_params.movie || !a_params.movie->GetVariable(&mcm, "_root.mcm") || !mcm.IsObject()) {
				return;
			}
			mcm.Invoke(original.c_str(), a_params.retVal, a_params.args, a_params.argCount);
		}

		// 1 line for each call the plugin answers, so the trace shows what the
		// page asked for and got. A change brings its new value as a third
		// argument.
		void TraceCall(const Params& a_params, const char* a_name, std::string_view a_id)
		{
			const auto sent = a_params.argCount > 2 ? std::format(" to {:s}", Shown(a_params.args[2])) : std::string{};
			const auto answer = a_params.retVal ? Shown(*a_params.retVal) : std::string{ "nothing" };
			Trace::Line("menu", "MCM {:s} {:s}{:s}, {:s} answers {:s}", a_name, a_id, sent, Name(), answer);
		}

		// Set by every call that reaches the plugin's GetModSettingBool, see
		// Ours.
		std::atomic<bool> g_heard{ false };

		// One handler for every member. CreateFunction gives each its place in
		// MEMBERS as userData.
		class Bridge final : public Scaleform::GFx::FunctionHandler
		{
		public:
			void Call(const Params& a_params) override
			{
				const auto place = reinterpret_cast<std::uintptr_t>(a_params.userData);
				if (place >= std::size(MEMBERS)) {
					return;
				}
				if (place == std::to_underlying(Member::kGetModSettingBool)) {
					g_heard.store(true);
				}
				const auto& member = MEMBERS[place];
				if (const auto id = IdOf(a_params, member.line)) {
					member.answer(a_params, *id);
					if (Trace::IsOpen()) {
						TraceCall(a_params, member.name, *id);
					}
				} else {
					Forward(a_params, member.name);
				}
			}
		};

		Bridge g_bridge;

		// Said once a session, since Wrap tries again every frame until MCM's
		// GetModSettingBool is wrapped.
		std::atomic<bool> g_warned{ false };

		// Moves the functions of MEMBERS on a_mcm to <name>_<function>, as
		// many as WrapCount says, and puts the plugin's in their place. False
		// when a_mcm already has the plugin's.
		// Each plugin of the library moves them under its own name, so a
		// second one wraps the first and hands it every call that is not its
		// own.
		bool Wrap(Scaleform::GFx::Movie& a_movie, Value& a_mcm)
		{
			if (a_mcm.HasMember(Moved(MEMBERS[std::to_underlying(Member::kGetModSettingBool)].name))) {
				return false;
			}

			for (std::uint32_t i = 0; i < WrapCount(); i++) {
				const auto* name = MEMBERS[i].name;
				const auto  moved = Moved(name);
				// A member is never moved twice, or the plugin's function would
				// be kept as MCM's and hand every other mod's call to itself.
				Value original;
				if (a_mcm.HasMember(moved) || !a_mcm.GetMember(name, &original) || original.IsUndefined()) {
					continue;
				}
				Value bridge;
				a_movie.CreateFunction(&bridge, &g_bridge, reinterpret_cast<void*>(static_cast<std::uintptr_t>(i)));
				if (!a_mcm.SetMember(moved, original) || !a_mcm.SetMember(name, bridge)) {
					Log::WarnOnce(g_warned, "MCM's {:s} could not be wrapped, so {:s}'s page cannot use it.", name, Name());
				}
			}
			return true;
		}

		// Whether a_mcm's GetModSettingBool is the plugin's, found by calling
		// it. A call for no mod is passed on to MCM's own, which answers false.
		bool Ours(Value& a_mcm)
		{
			g_heard.store(false);
			Value answer;
			a_mcm.Invoke("GetModSettingBool", &answer, std::array{ Value(""), Value("") });
			return g_heard.load();
		}

		// -------------------------------------------------------------------
		// The main and pause menus
		// -------------------------------------------------------------------

		std::atomic<bool> g_said{ false };

		// Called every frame while the main or pause menu is open. MCM sets
		// root.mcm while the movie loads, and by the first frame every plugin
		// has had the movie, so the order the plugin and MCM load in does not
		// matter. Without MCM there is never a root.mcm.
		class FrameListener final : public Scaleform::GFx::FunctionHandler
		{
		public:
			void Call(const Params& a_params) override
			{
				if (Due()) {
					Write();
				}
				if (a_params.movie) {
					GiveHoverBack(*a_params.movie);
					Layout(*a_params.movie);
					ShutLocked(*a_params.movie);
					if (g_refresh.exchange(false)) {
						RefreshMcm(*a_params.movie);
					}
				}

				Value mcm;
				if (!a_params.movie || !a_params.movie->GetVariable(&mcm, "_root.mcm") || !mcm.IsObject()) {
					return;
				}
				if (Wrap(*a_params.movie, mcm) && !g_said.load() && Ours(mcm)) {
					g_said.store(true);
					REX::INFO("The MCM page reads and writes {:s}'s settings.", Name());
				}
			}
		};

		FrameListener g_frameListener;
	}

	// For a plugin with presets the file and the value at which the line goes
	// are the pick's as the change is made, and a key changed again for
	// another file, as after a pick, is a change of its own.
	void Owe(std::string_view a_section, std::string_view a_key, std::string_view a_before, std::string_view a_now, std::string_view a_default)
	{
		std::filesystem::path file;
		std::string           fallback{ a_default };
		if (Given().presets) {
			file = Presets::Target(a_section, a_key);
			fallback = Presets::Base(a_section, a_key).value_or(fallback);
		}
		const std::scoped_lock l{ g_owedLock };
		const auto             it = std::ranges::find_if(g_owed, [&](const Change& a_change) { return a_change.key == a_key && a_change.file == file; });
		if (it == g_owed.end()) {
			g_owed.push_back({ std::string{ a_section }, std::string{ a_key }, std::string{ a_before }, std::string{ a_now }, std::move(fallback), std::move(file) });
		} else {
			it->now = a_now;
		}
		g_changedAt.Now();
	}

	std::string Shown(const Value& a_value, bool a_short)
	{
		if (a_value.IsBoolean()) {
			return a_value.GetBoolean() ? "true" : "false";
		}
		if (a_value.IsString()) {
			return std::format("\"{:s}\"", a_value.GetString() ? a_value.GetString() : "");
		}
		if (a_short) {
			return std::format("{:g}", Flash::AsNumber(a_value));
		}
		if (Flash::IsAnyNumber(a_value)) {
			return std::format("{}", Flash::AsNumber(a_value));
		}
		if (a_value.IsArray()) {
			std::string list;
			for (std::uint32_t i = 0; i < a_value.GetArraySize(); i++) {
				Value element;
				a_value.GetElement(i, &element);
				list += (i == 0 ? "" : ", ") + Shown(element);
			}
			return std::format("[{:s}]", list);
		}
		return "nothing";
	}

	void WriteOwed(std::string_view a_what)
	{
		const auto written = Write();
		Trace::Line("menu", "MCM owed {:d} {:s}, written before the {:s}.", written, written == 1 ? "change" : "changes", a_what);
	}

	void RefreshSoon()
	{
		g_refresh.store(true);
	}

	Value Menus(Scaleform::GFx::Movie& a_movie)
	{
		Value menus;
		return a_movie.GetVariable(&menus, "_root.Menu_mc") && menus.IsObject() ? menus : Value{};
	}

	void OnMovieLoaded(Scaleform::GFx::Movie& a_movie, std::string_view a_file)
	{
		if (!Movies::IsMovie(a_file, "MainMenu.swf"sv)) {
			return;
		}

		switch (Flash::Listen(a_movie, g_frameListener)) {
		case Flash::Heard::kNoStage:
			REX::WARN("The main or pause menu has no stage to listen on, so {:s}'s settings page cannot answer this time.", Name());
			break;
		case Flash::Heard::kRefused:
			REX::WARN("The main or pause menu refused the frame listener, so {:s}'s settings page cannot answer this time.", Name());
			break;
		case Flash::Heard::kListening:
			break;
		}
	}
}

// The set and keep and the reset to defaults are declared in hxef/Settings.h,
// here beside Owe, which keeps a change as the page's own.
namespace hxef::Settings
{
	namespace
	{
		// Sets a_live to a_value, but a switch or stepper left to another
		// mod. Bug report logs switches the trace logs as the page does. With
		// a_asPageChange it is kept and logged as the page's own change, and
		// Followed hears it. Whether it changed.
		template <class T>
		bool SetTo(Live<T>& a_live, T a_value, bool a_asPageChange)
		{
			if (Patch::IsYielded(a_live)) {
				return false;
			}
			const auto before = a_live.GetValue();
			if (before == a_value) {
				return false;
			}
			a_live.SetValue(a_value);
			if constexpr (std::is_same_v<T, bool>) {
				if (&a_live == &bTraceLogs) {
					Trace::Switch(a_value);
				}
			}
			if (a_asPageChange) {
				Mcm::Owe(a_live.section, a_live.key, Word(before), Word(a_value), Word(a_live.GetValueDefault()));
				Mcm::HoldAndFollow(a_live);
				// MCM reads every page's values only as it opens or refreshes,
				// so without this a row moved here shows its old value on its
				// page until MCM is opened again.
				Mcm::RefreshSoon();
			}
			return true;
		}
	}

	bool SetAndKeep(Live<bool>& a_setting, bool a_value)
	{
		return SetTo(a_setting, a_value, true);
	}

	bool SetAndKeep(Live<std::int32_t>& a_setting, std::int32_t a_value)
	{
		return SetTo(a_setting, a_value, true);
	}

	bool SetAndKeep(Live<float>& a_setting, float a_value)
	{
		return SetTo(a_setting, a_value, true);
	}

	std::size_t ResetToDefaults(std::span<const Setting> a_settings, bool a_asPageChanges)
	{
		std::size_t changed = 0;
		for (const auto& setting : a_settings) {
			std::visit([&](auto* a_live) {
				if (SetTo(*a_live, a_live->GetValueDefault(), a_asPageChanges)) {
					++changed;
				}
			}, setting);
		}
		return changed;
	}
}
