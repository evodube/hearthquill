#include "BookPool.h"
#include "BookText.h"
#include "Serialization.h"
#include "Overlay.h"
#include "Audio.h"
#include "Sync.h"
#include "SmfPage.h"
#include "WebMenu.h"
#include "Hub.h"
#include <thread>
#include "lab/Render3D.h"
#include "lab/Scene.h"

namespace
{
	std::uint32_t g_menuKey = 0x40;   // F6 (DirectInput scan code); Hearthquill.ini [General] iMenuKey

	void InitLog()
	{
		auto path = logger::log_directory();
		if (!path) return;
		*path /= "Hearthquill.log";
		auto sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>(path->string(), true);
		auto log = std::make_shared<spdlog::logger>("global", std::move(sink));
		log->set_level(spdlog::level::info);
		log->flush_on(spdlog::level::info);
		spdlog::set_default_logger(std::move(log));
		spdlog::set_pattern("[%H:%M:%S] [%l] %v");
	}

	void LoadIni()
	{
		g_menuKey = GetPrivateProfileIntA("General", "iMenuKey", 0x40, (std::filesystem::current_path() / "Data\\SKSE\\Plugins\\Hearthquill.ini").string().c_str());
		logger::info("menu key: scan code {:#x}", g_menuKey);
	}

	// using the printing press opens the menu on the Print tab
	struct Activate : RE::BSTEventSink<RE::TESActivateEvent>
	{
		RE::BSEventNotifyControl ProcessEvent(const RE::TESActivateEvent* e, RE::BSTEventSource<RE::TESActivateEvent>*) override
		{
			if (!e || !e->objectActivated || e->actionRef.get() != RE::PlayerCharacter::GetSingleton())
				return RE::BSEventNotifyControl::kContinue;
			auto* base = e->objectActivated->GetBaseObject();
			const auto* press = RE::TESDataHandler::GetSingleton()->LookupForm(hq::pool::kPress, hq::pool::kPlugin);
			if (base && base == press) hq::overlay::Open("print");
			return RE::BSEventNotifyControl::kContinue;
		}
		static Activate* Get() { static Activate a; return &a; }
	};

	void OnMessage(SKSE::MessagingInterface::Message* m)
	{
		switch (m->type) {
		case SKSE::MessagingInterface::kPostLoad:
			hq::smf::Register();       // the settings page in SKSE Menu Framework, if it's installed
			hq::hub::Register();       // Hearthhub's launcher, if it's installed (every plugin is loaded by now)
			break;
		case SKSE::MessagingInterface::kDataLoaded:
			hq::tr::Load();            // the game language's translation, if any
			{   // Settings' Judge the writing (on: pasted text, time and gibberish count against a book)
				const auto ini = (std::filesystem::current_path() / "Data\\SKSE\\Plugins\\Hearthquill.ini").string();
				hq::rules::SetJudging(GetPrivateProfileIntA("General", "bJudgeWriting", 1, ini.c_str()) != 0);
			}
			hq::rules::LoadWords();   // the dictionaries a book's craft is judged by (before any book is priced)
			hq::webmenu::Startup();    // the menu as a Magelight UI page, if Magelight is installed
			if (!hq::pool::Init()) return;
			hq::booktext::Install();
			hq::overlay::SetMenuKey(g_menuKey);
			hq::overlay::Install();   // the menu (ImGui over the game; the menu key opens and closes it)
			Scene::Register();        // the print run's scene (its menu pauses the game)
			Render3D::Prewarm();      // its shaders, compiled in the background
			Audio::LoadGold();        // Skyrim's own coin sounds, from its archive
			std::thread([] { Audio::Ready(); }).detach();   // the sound bank loaded now, so the first sound is on time
			RE::ScriptEventSourceHolder::GetSingleton()->AddEventSink(Activate::Get());
			hq::sync::InstallSales();     // printed copies sold to merchants: reputation and the market week
			break;
		case SKSE::MessagingInterface::kPostLoadGame:
		case SKSE::MessagingInterface::kNewGame:
			hq::overlay::Close();
			break;
		default:
			break;
		}
	}
}

SKSEPluginLoad(const SKSE::LoadInterface* skse)
{
	InitLog();
	SKSE::Init(skse);
	logger::info("Hearthquill {}", SKSE::PluginDeclaration::GetSingleton()->GetVersion().string());
	LoadIni();
	hq::save::Install();
	SKSE::GetMessagingInterface()->RegisterListener(OnMessage);
	return true;
}
