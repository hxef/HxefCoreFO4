#include "hxef/Plugin.h"

#include "hxef/Events.h"
#include "hxef/Feature.h"
#include "hxef/Log.h"
#include "hxef/Movies.h"
#include "hxef/Patch/Patch.h"
#include "hxef/Runtime.h"
#include "hxef/Settings.h"
#include "hxef/Text.h"
#include "hxef/Trace.h"

#include <spdlog/details/os.h>

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <ctime>
#include <format>
#include <ranges>
#include <string>
#include <string_view>

namespace hxef
{
	RE::TESDataHandler* g_dataHandler = nullptr;

	namespace
	{
		// What the plugin handed Run, kept for Given. Set once before any
		// other thread runs, so reading it needs no lock.
		Options g_options;

		// The thread that called Run. F4SE loads every plugin on the game's
		// main thread, the 1 that later runs F4SE's task queue. 0 before Run.
		std::atomic<std::uint32_t> g_mainThread{ 0 };

		// -------------------------------------------------------------------
		// What the log names
		// -------------------------------------------------------------------

		// When the linker wrote this DLL, in local time, read off the DLL's own
		// header. Every build carries its own, so the log can say which one ran.
		std::string LinkTime()
		{
			const auto  base = REX::FModule::GetCurrentModule().GetBaseAddress();
			const auto* dos = reinterpret_cast<const REX::W32::IMAGE_DOS_HEADER*>(base);
			const auto* nt = reinterpret_cast<const REX::W32::IMAGE_NT_HEADERS64*>(base + dos->lfanew);
			const auto  tm = spdlog::details::os::localtime(static_cast<std::time_t>(nt->fileHeader.timeDateStamp));
			return std::format("{:04d}-{:02d}-{:02d} {:02d}:{:02d}:{:02d}", tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday,
				tm.tm_hour, tm.tm_min, tm.tm_sec);
		}

		// -------------------------------------------------------------------
		// Walking the feature table
		// -------------------------------------------------------------------

		// Set as Install begins, so it runs once whichever message starts it.
		// A second pass would be refused at every place as patched twice,
		// while a hook that keeps the function it replaced would keep none.
		std::atomic<bool> g_installBegan{ false };

		// Patches the game for every row, in the order of the list.
		void Install()
		{
			g_installBegan.store(true);
			// Every place is still patched, so turning it on in play needs no
			// restart.
			if (!Settings::MasterOn()) {
				REX::INFO("All of {:s} is off ({:s}=false), so no feature changes anything until it is turned on in MCM.",
					Name(), Settings::MasterSwitch()->key);
			}
			for (const auto& feature : Features()) {
				if (!feature.Install) {
					continue;
				}
				// A row whose switch went off with a part an earlier row lost, when
				// its feature builds on that part. That row's turn already said so
				// in the main log.
				if (!feature.Runs()) {
					continue;
				}
				if (feature.on && !feature.on.On()) {
					REX::INFO("{:s}: switched off with {:s}={:s}, so it changes nothing while it is off.",
						Text::PartLogName(feature.part), feature.on.Setting()->key, feature.on.OffWord());
				}
				Patch::Begin(feature);
				feature.Install();
				Patch::End();
			}
			Patch::SayOnTop();

			// What the install left to other mods and what it shares with them, at
			// once, with the switches it turned off.
			if (!Patch::LeftLine().empty() || !Patch::SharedLine().empty()) {
				Settings::ReportLine();
			}
		}

		// -------------------------------------------------------------------
		// The main menu opening
		// -------------------------------------------------------------------

		// The main menu opening ends the game that was played, since a coc from
		// there starts one with no save load or new game message. The line, the
		// mark and the plugin's work are queued as 1 task, since the game sends
		// this while it works on its menus.
		class MainMenuSink final : public RE::BSTEventSink<RE::MenuOpenCloseEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(const RE::MenuOpenCloseEvent& a_event, RE::BSTEventSource<RE::MenuOpenCloseEvent>*) override
			{
				if (a_event.opening && a_event.menuName == RE::MainMenu::MENU_NAME) {
					Events::Later([] {
						REX::INFO("The main menu has opened.");
						Trace::Mark("MAINMENU", "the main menu has opened");
						OnMainMenu();
					});
				}
				return RE::BSEventNotifyControl::kContinue;
			}
		};

		// UI lasts as long as the game, so the sink is added at the first data
		// load only.
		void WatchMainMenu()
		{
			Events::WatchOnce<MainMenuSink>(RE::UI::GetSingleton());
		}

		// -------------------------------------------------------------------
		// F4SE's messages
		// -------------------------------------------------------------------

		// The library's own work for 1 message. A return here still leads to
		// the plugin's OnMessage after it, see MessageHandler.
		void Handle(F4SE::MessagingInterface::Message* a_msg)
		{
			// Every plugin has loaded and run its PostLoad, and no game thread
			// runs yet. A DLL that patched the same code as it loaded got there
			// first. The plugin runs on top of a plain hook it finds there and
			// leaves anything else to that DLL, see Patch/Patch.h.
			if (a_msg->type == F4SE::MessagingInterface::kPostPostLoad) {
				if (!g_installBegan.load()) {
					REX::INFO("Every plugin has loaded, so {:s} patches the game now.", Name());
					Install();
				}
				return;
			}

			if (a_msg->type == F4SE::MessagingInterface::kPreLoadGame) {
				const auto name = SaveName(*a_msg);
				REX::INFO("Loading the save {:s}.", name);
				Trace::Mark("LOAD", "loading the save {:s}", name);
				return;
			}

			// A save loaded or a new game begun. The settings are not read again,
			// see hxef/Settings.h.
			if (a_msg->type == F4SE::MessagingInterface::kPostLoadGame ||
				a_msg->type == F4SE::MessagingInterface::kNewGame) {
				if (a_msg->type == F4SE::MessagingInterface::kNewGame) {
					REX::INFO("A new game has begun.");
					Trace::Mark("NEWGAME", "a new game has begun");
				} else {
					const auto loaded = static_cast<bool>(a_msg->data);
					REX::INFO("The save {:s}.", loaded ? "has loaded" : "did not load");
					Trace::Mark("LOADED", "the save {:s}", loaded ? "has loaded" : "did not load");
				}
				OnLoadRecheck(*a_msg, Moment::kBefore);
				// Every patch is read back before the save plays, see
				// Patch::Recheck.
				Patch::Recheck(a_msg->type == F4SE::MessagingInterface::kNewGame ? "a new game has begun" :
				               static_cast<bool>(a_msg->data)                       ? "the save has loaded" :
				                                                                      "the save did not load");
				OnLoadRecheck(*a_msg, Moment::kAfter);
				// The Settings line, with what the recheck left to another mod.
				Settings::ReportLine();
				return;
			}

			if (a_msg->type != F4SE::MessagingInterface::kGameDataReady) {
				return;
			}

			// kGameDataReady says true once every file has loaded, at the start and
			// after every full reset, which is the game deleting every form and
			// loading every file again after a prompt about changed DLC, Creations
			// or a save's load order. Just before the deleting it says false. Every
			// form and the player come back at new addresses, so false is where
			// every feature releases its forms and true is where it reads them
			// again.
			const auto features = Features();
			if (!static_cast<bool>(a_msg->data)) {
				REX::INFO("The game is deleting every form to load every file again.");
				Trace::Mark("RESET", "the game is deleting every form to load every file again");
				// Backward, so a feature releases its forms before anything it read
				// from does.
				for (const auto& feature : std::views::reverse(features)) {
					if (feature.Unload) {
						feature.Unload();
					}
				}
				return;
			}

			g_dataHandler = RE::TESDataHandler::GetSingleton();
			if (!g_dataHandler) {
				REX::FAIL("No TESDataHandler, aborting."sv);
			}

			Trace::Mark("DATA", "every file has loaded");

			// After the plugin's OnMessage, so a sink it adds there comes first,
			// and before every Load, so the sinks the rows add come after it.
			WatchMainMenu();

			// The language files first, so every line a Load builds is in the
			// player's language. The game has read sLanguage by now.
			Text::Load();
			for (const auto& feature : features) {
				if (feature.Load) {
					feature.Load();
				}
			}

			// A check of the patches once every file has loaded, which finds a DLL
			// that patched as game data loaded. The summary is due as well when it
			// reads differently with the game settings loaded, since some places
			// count for a piece only then.
			if (Patch::Recheck("every file has loaded") || Patch::KeepSummary(Patch::Summary())) {
				Settings::ReportLine();
			}
		}

		// The plugin's OnMessage before and after the library's own work, for
		// every message.
		void MessageHandler(F4SE::MessagingInterface::Message* a_msg)
		{
			if (!a_msg) {
				return;
			}
			// A plugin that throws while F4SE sends a message to every plugin
			// stops that send for every listener after it, and F4SE says so
			// only in f4se.log. A throw at kPostLoad also loses kPostPostLoad.
			// The library checks at the first kGameDataReady, and Install runs
			// there, late, as game threads run, before anything of the data
			// load, so the plugin is not left unpatched and silent for the
			// whole session.
			if (a_msg->type == F4SE::MessagingInterface::kGameDataReady && !g_installBegan.load()) {
				REX::WARN("F4SE never said that every plugin has loaded (PostPostLoad), since another plugin broke F4SE's start, see \"exception occurred while loading plugins\" in f4se.log. So {:s} patches the game now, late.",
					Name());
				Install();
			}
			OnMessage(*a_msg, Moment::kBefore);
			Handle(a_msg);
			OnMessage(*a_msg, Moment::kAfter);
		}
	}

	// -------------------------------------------------------------------
	// The plugin loads
	// -------------------------------------------------------------------

	const Options& Given()
	{
		return g_options;
	}

	std::string_view Name()
	{
		return g_options.name ? std::string_view{ g_options.name } : std::string_view{};
	}

	bool Events::OnMainThread()
	{
		const auto main = g_mainThread.load();
		return main != 0 && main == REX::W32::GetCurrentThreadId();
	}

	std::string PluginVersion()
	{
		const auto version = F4SE::GetPluginVersion();
		return std::format("{:d}.{:d}.{:d}", version.major(), version.minor(), version.patch());
	}

	// No save name is longer than a Windows path, 260.
	std::string_view SaveName(const F4SE::MessagingInterface::Message& a_msg)
	{
		// kPostLoadGame's data is a bool, so only these 4 carry a name.
		using Type = F4SE::MessagingInterface;
		const auto named = a_msg.type == Type::kPreLoadGame || a_msg.type == Type::kPreSaveGame ||
		                   a_msg.type == Type::kPostSaveGame || a_msg.type == Type::kDeleteGame;
		const auto* name = named ? static_cast<const char*>(a_msg.data) : nullptr;
		if (!name) {
			return "an unnamed save"sv;
		}
		const std::string_view text{ name, std::min<std::size_t>(a_msg.dataLen, 260) };
		return text.substr(0, text.find('\0'));
	}

	bool Run(const F4SE::LoadInterface* a_f4se, const Options& a_options)
	{
		// First, since the settings, the logs and their lines read it.
		g_options = a_options;
		g_mainThread.store(REX::W32::GetCurrentThreadId());

		// The settings first, since the log is opened at the level they name. What
		// was read is reported after F4SE::Init.
		Settings::Load();

		// The game and F4SE versions the main log and the support check read.
		Runtime::Set(a_f4se->RuntimeVersion(), a_f4se->F4SEVersion());

		// F4SE::Init opens no log, since Log::OpenMain opens the main log right
		// after, see hxef/Log.h. The trampoline is a block of executable memory
		// near the game that patched calls jump through, since a call can only
		// reach 2 gigabytes and Windows can load the plugin anywhere. Each hooked
		// call takes its own stub, 14 bytes, or 8 for a call through a pointer, so
		// the plugin can hand each site on to what it found there. Its size is
		// Options::trampolineSize.
		F4SE::Init(a_f4se, {
							  .log = false,
							  .trampoline = true,
							  .trampolineSize = a_options.trampolineSize,
						  });

		// After F4SE::Init, which names the save folder the main log sits in.
		Log::OpenMain();

		// After the main log, which the trace logs sit beside.
		Trace::Open();

		const auto built = LinkTime();
		REX::INFO("{} v{} loaded, built {:s}.", F4SE::GetPluginName(), F4SE::GetPluginVersion().string(), built);
		Trace::Mark("PLUGIN", "{} v{} built {:s}", F4SE::GetPluginName(), F4SE::GetPluginVersion().string(), built);
		REX::INFO("{:s}", Runtime::Line());

		// A game the runtime check does not know has no address the plugin can
		// look up, so the plugin stays off there and returns false.
		if (RE::GetRuntime() == RE::Runtime::kUnknown) {
			return false;
		}
		Settings::Report();

		const auto messaging = F4SE::GetMessagingInterface();
		if (!messaging || !messaging->RegisterListener(MessageHandler)) {
			REX::ERROR("Failed to register messaging listener.");
			return false;
		}

		// The one entry point for the menu movies. F4SE takes one registration per
		// plugin, and only while the plugin loads.
		Movies::Install();

		// After the Settings line as typed, with 1 line for each number held
		// and the line again, see Options::holdNumbers.
		if (a_options.holdNumbers && Settings::HoldInRange() > 0) {
			Settings::ReportLine(false);
		}
		return true;
	}
}
