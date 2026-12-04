#include "WebUi.h"

#include "Sync.h"
#include "State.h"

#include "magelight/MagelightUI_API.h"

#include <nlohmann/json.hpp>

namespace hq::webui
{
	namespace ML = MAGELIGHT_API;

	namespace
	{
		const ML::MagelightApi4* g_api = nullptr;
		ML::ModId                g_mod = 0;
		ML::ViewId               g_view = 0;
		bool                     g_domReady = false;
		std::uint32_t            g_bootedGen = 0;     // the save generation the page was booted with (0: not booted)
		bool                     g_open = false;
		bool                     g_wantOpen = false;
		std::string              g_tab = "desk";

		bool Host(std::uint32_t v) { return g_api && g_api->hostVersionNumber >= v; }
		void Call(const char* fn, const std::string& arg) { if (g_api && g_view) g_api->InteropCall(g_view, fn, arg.c_str()); }

		std::string PagePath()
		{
			wchar_t buf[MAX_PATH]{};
			GetModuleFileNameW(nullptr, buf, MAX_PATH);
			const auto p = std::filesystem::path(buf).parent_path() / L"Data" / L"Magelight" / L"Hearthquill" / L"views" / L"menu" / L"index.html";
			std::error_code ec;
			if (!std::filesystem::exists(p, ec)) return {};
			const auto u = p.u8string();
			return std::string(reinterpret_cast<const char*>(u.data()), u.size());
		}

		// once the page is loaded and booted with this save, refresh what may have changed and ask for UI mode
		void Continue()
		{
			if (!g_wantOpen || !g_domReady) return;
			const auto gen = GetState().gen;
			if (g_bootedGen && g_bootedGen != gen) {   // booted with another save: load the page fresh
				g_domReady = false;
				g_bootedGen = 0;
				g_api->ReloadView(g_view);
				return;   // DOM ready comes back here
			}
			if (!g_bootedGen) {
				Call("hqBoot", sync::ForPage());
				g_bootedGen = gen;
			} else {
				Call("hqRefresh", sync::Refresh());
			}
			Call("hqTab", g_tab);
			std::uint32_t flags = ML::kUIModeFlagPause;
			if (Host(10100)) flags |= ML::kUIModeFlagReclaim;
			if (const auto r = g_api->RequestUIMode(g_view, flags); r != ML::Result::Ok) {
				g_wantOpen = false;
				logger::info("menu: UI mode refused ({}: {})", static_cast<int>(r), g_api->GetLastErrorMessage(g_mod));
			}
		}

		void OnSave(ML::ViewId, const char* a_arg, void*) { if (a_arg) sync::FromPage(a_arg); }

		void OnUi(ML::ViewId, const char* a_arg, void*)
		{
			const auto j = nlohmann::json::parse(a_arg ? a_arg : "", nullptr, false);
			if (j.is_discarded()) return;
			if (j.contains("run")) {
				// a print run happens on the real press in the world
				Close();
				RE::DebugNotification("Printing on the press in the world isn't in this build yet.");
				logger::info("print run asked for: book {}, {} copies", j["run"].value("book", 0), j["run"].value("n", 0));
			}
		}

		void OnEvent(const ML::EventData* e, void*)
		{
			if (!e || (e->view && e->view != g_view)) return;
			switch (e->type) {
			case ML::Event::ViewDomReady:
			case ML::Event::ViewReloaded:
				g_domReady = true;
				g_bootedGen = 0;
				Continue();
				break;
			case ML::Event::ViewLoadFailed:
				logger::error("menu page didn't load ({})", e->detail ? e->detail : "");
				break;
			case ML::Event::UIModeEntered:
				g_open = true;
				g_wantOpen = false;
				g_api->ShowView(g_view, true);
				break;
			case ML::Event::UIModeExited:
			case ML::Event::UIModeRefused:
				g_open = false;
				g_wantOpen = false;
				g_api->ShowView(g_view, false);
				break;
			case ML::Event::ConsoleMessage:
				if (e->x >= 1) logger::warn("menu page{} line {}: {}", e->x >= 2 ? " error" : "", e->y, e->detail ? e->detail : "");
				break;
			default:
				break;
			}
		}

		void OnLog(int a_level, const char* a_msg, void*) { if (a_level >= 1) logger::warn("Magelight: {}", a_msg ? a_msg : ""); }
	}

	void Startup()
	{
		g_api = ML::RequestApi4();
		if (!g_api) {
			logger::warn("Magelight UI isn't installed: Hearthquill's menu needs it");
			return;
		}
		const std::string page = PagePath();
		if (page.empty()) {
			logger::error("Data\\Magelight\\Hearthquill\\views\\menu\\index.html is missing");
			g_api = nullptr;
			return;
		}
		ML::ModDesc d{};
		d.size = sizeof(d);
		d.modId = "Hearthquill";
		d.displayName = "Hearthquill";
		d.minHostVersion = ML::PackVersion(1, 5, 0);
		d.callbackThread = ML::CallbackThread::GameThread;
		d.onEvent = &OnEvent;
		d.onLog = &OnLog;
		if (const auto r = g_api->RegisterMod(&d, &g_mod); r != ML::Result::Ok) {
			logger::warn("Magelight UI {}: couldn't register (result {}; needs 1.5.0 or newer)", g_api->hostVersion, static_cast<int>(r));
			g_api = nullptr;
			return;
		}
		ML::ViewDesc vd{};
		vd.size = sizeof(vd);
		vd.name = "menu";
		vd.htmlPath = page.c_str();
		vd.anchor = ML::Anchor::TopLeft;
		vd.fullscreen = true;
		vd.startVisible = false;
		vd.layer = ML::Layer::Panel;
		if (g_api->CreateViewEx(g_mod, &vd, &g_view) != ML::Result::Ok || !g_view) {
			logger::error("Magelight UI: the menu page wasn't made ({})", g_api->GetLastErrorMessage(g_mod));
			g_view = 0;
			return;
		}
		g_api->RegisterJSListenerEx(g_view, "hq", &OnSave, nullptr);
		g_api->RegisterJSListenerEx(g_view, "ui", &OnUi, nullptr);
		logger::info("Magelight UI {}: the menu is its page", g_api->hostVersion);
	}

	void Open(std::string_view tab)
	{
		if (!g_api || !g_view || g_open || g_wantOpen) return;
		g_tab = tab;
		g_wantOpen = true;
		Continue();
	}

	void Close()
	{
		if (g_api && g_mod && (g_open || g_wantOpen)) g_api->ReleaseUIMode(g_mod);
		g_wantOpen = false;
	}

	bool IsOpen() { return g_open || g_wantOpen; }

	void SaveLoaded() { Close(); }   // GetState().gen moved on with the load: Continue() reboots the page
}
