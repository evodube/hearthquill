#include "BookPool.h"
#include "BookText.h"
#include "Serialization.h"
#include "WebUi.h"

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
		g_menuKey = GetPrivateProfileIntA("General", "iMenuKey", 0x40, "Data\\SKSE\\Plugins\\Hearthquill.ini");
		logger::info("menu key: scan code {:#x}", g_menuKey);
	}

	// the menu key opens the writing desk, when no other menu is up
	struct Keys : RE::BSTEventSink<RE::InputEvent*>
	{
		RE::BSEventNotifyControl ProcessEvent(RE::InputEvent* const* a_ev, RE::BSTEventSource<RE::InputEvent*>*) override
		{
			for (auto* e = a_ev ? *a_ev : nullptr; e; e = e->next) {
				if (e->GetEventType() != RE::INPUT_EVENT_TYPE::kButton) continue;
				const auto* b = e->AsButtonEvent();
				if (!b || b->GetDevice() != RE::INPUT_DEVICE::kKeyboard || !b->IsDown() || b->GetIDCode() != g_menuKey) continue;
				auto* ui = RE::UI::GetSingleton();
				if (!ui || ui->GameIsPaused() || ui->IsMenuOpen(RE::Console::MENU_NAME) || hq::webui::IsOpen()) continue;
				hq::webui::Open("desk");
			}
			return RE::BSEventNotifyControl::kContinue;
		}
		static Keys* Get() { static Keys k; return &k; }
	};

	// using the printing press opens the menu on the Print tab
	struct Activate : RE::BSTEventSink<RE::TESActivateEvent>
	{
		RE::BSEventNotifyControl ProcessEvent(const RE::TESActivateEvent* e, RE::BSTEventSource<RE::TESActivateEvent>*) override
		{
			if (!e || !e->objectActivated || e->actionRef.get() != RE::PlayerCharacter::GetSingleton())
				return RE::BSEventNotifyControl::kContinue;
			auto* base = e->objectActivated->GetBaseObject();
			const auto* press = RE::TESDataHandler::GetSingleton()->LookupForm(hq::pool::kPress, hq::pool::kPlugin);
			if (base && base == press) hq::webui::Open("print");
			return RE::BSEventNotifyControl::kContinue;
		}
		static Activate* Get() { static Activate a; return &a; }
	};

	void OnMessage(SKSE::MessagingInterface::Message* m)
	{
		switch (m->type) {
		case SKSE::MessagingInterface::kDataLoaded:
			if (!hq::pool::Init()) return;
			hq::booktext::Install();
			hq::webui::Startup();   // (Magelight wants its mods registered by kDataLoaded)
			RE::ScriptEventSourceHolder::GetSingleton()->AddEventSink(Activate::Get());
			RE::BSInputDeviceManager::GetSingleton()->AddEventSink(Keys::Get());
			break;
		case SKSE::MessagingInterface::kPostLoadGame:
		case SKSE::MessagingInterface::kNewGame:
			hq::webui::SaveLoaded();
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
