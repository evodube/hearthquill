#include "Hub.h"
#include "Overlay.h"

#include "HearthhubAPI.h"

namespace hq::hub
{
	namespace
	{
		constexpr const char* kId = "Hearthquill.Desk";   // never change: Hearthhub keeps the player's choice by it
		std::string g_keyName;
	}

	void Register()
	{
		const auto* hub = HearthhubAPI::Get();
		if (!hub) {
			logger::info("Hearthhub not installed: the menu key opens the menu");
			return;
		}
		g_keyName = overlay::KeyName(overlay::GetMenuKey());
		HearthhubAPI::EntryV1 e{};
		e.id = kId;
		e.modName = "Hearthquill";
		e.label = "Writing desk";
		e.description = "Write, bind, print and sell your books";
		e.nativeKey = g_keyName.c_str();
		e.accent = 0xC9A46A;
		e.Open = [](void*) { return overlay::LauncherOpen(); };
		e.Close = [](void*) { overlay::Close(); };
		e.IsOpen = [](void*) { return overlay::IsOpen(); };
		e.SetNativeKeyEnabled = [](void*, bool on) { overlay::SetMenuKeyEnabled(on); };
		if (hub->RegisterEntry(&e)) logger::info("Hearthhub: joined its launcher (menu key {})", hub->IsManaged(kId) ? "handed to it" : "kept");
		else logger::warn("Hearthhub: joining failed; the menu key works on its own");
	}

	void KeyChanged()
	{
		if (const auto* hub = HearthhubAPI::Get()) {
			const auto name = overlay::KeyName(overlay::GetMenuKey());
			hub->SetNativeKey(kId, name.c_str());
		}
	}
}
