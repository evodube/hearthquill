#include "BookPool.h"
#include "BookText.h"
#include "Serialization.h"
#include "Ui.h"

namespace
{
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

	// using the printing press opens the menu on the Print tab
	struct Activate : RE::BSTEventSink<RE::TESActivateEvent>
	{
		RE::BSEventNotifyControl ProcessEvent(const RE::TESActivateEvent* e, RE::BSTEventSource<RE::TESActivateEvent>*) override
		{
			if (!e || !e->objectActivated || e->actionRef.get() != RE::PlayerCharacter::GetSingleton())
				return RE::BSEventNotifyControl::kContinue;
			auto* base = e->objectActivated->GetBaseObject();
			const auto* press = RE::TESDataHandler::GetSingleton()->LookupForm(hq::pool::kPress, hq::pool::kPlugin);
			if (base && base == press) hq::ui::Open("print");
			return RE::BSEventNotifyControl::kContinue;
		}
		static Activate* Get() { static Activate a; return &a; }
	};

	void OnMessage(SKSE::MessagingInterface::Message* m)
	{
		if (m->type != SKSE::MessagingInterface::kDataLoaded) return;
		if (!hq::pool::Init()) return;
		hq::booktext::Install();
		hq::ui::Init();
		RE::ScriptEventSourceHolder::GetSingleton()->AddEventSink(Activate::Get());
	}
}

SKSEPluginLoad(const SKSE::LoadInterface* skse)
{
	InitLog();
	SKSE::Init(skse);
	logger::info("Hearthquill {}", SKSE::PluginDeclaration::GetSingleton()->GetVersion().string());
	SKSE::AllocTrampoline(64);
	hq::save::Install();
	SKSE::GetMessagingInterface()->RegisterListener(OnMessage);
	return true;
}
