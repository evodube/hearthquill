#include "WebMenu.h"

#include "Audio.h"
#include "BookPool.h"
#include "GameCursor.h"
#include "Overlay.h"
#include "Print.h"
#include "Rules.h"
#include "State.h"
#include "Sync.h"

#include "magelight/MagelightUI_API.h"

#include <nlohmann/json.hpp>

namespace hq::webmenu
{
	namespace ML = MAGELIGHT_API;
	using json = nlohmann::json;

	namespace
	{
		const ML::MagelightApi4* g_api = nullptr;
		ML::ModId                g_mod = 0;
		ML::ViewId               g_view = 0;
		std::atomic<bool>        g_dead{ false };
		std::atomic<bool>        g_open{ false }, g_wantOpen{ false };
		bool                     g_domReady = false, g_langSent = false, g_pushed = false;
		std::mutex               g_mtx;
		std::string              g_tab = "desk", g_result;
		struct Run { int book = -1, n = 0, pages = 0; } g_run;   // a print run asked for: it starts once the page is shut

		// the page's size (Settings: Interface size, Text size), Hearthquill.ini [General] fUIScale / fFontScale
		std::string IniPath() { return (std::filesystem::current_path() / "Data\\SKSE\\Plugins\\Hearthquill.ini").string(); }
		float IniFloat(const char* key, float def, float lo, float hi)
		{
			char buf[32]{};
			GetPrivateProfileStringA("General", key, "", buf, sizeof buf, IniPath().c_str());
			char* end = nullptr;
			const float v = std::strtof(buf, &end);
			return end && end != buf ? std::clamp(v, lo, hi) : def;
		}
		void IniWrite(const char* key, float v) { char b[16]; std::snprintf(b, sizeof b, "%.2f", v); WritePrivateProfileStringA("General", key, b, IniPath().c_str()); }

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

		// what the page can't work out itself: each bound book judged by its writing (the dictionaries are here), the
		// cover meshes, the materials by the game's own (translated) names, the hotkey, the sound levels, the last run
		struct Judged { double eff = 0, craft = 0; };
		Judged Judge(const std::string& text, const json& effJ)
		{
			static std::unordered_map<std::size_t, Judged> cache;
			const std::string vis = rules::VisibleText(text);
			rules::Effort e;
			if (effJ.is_object()) e = { effJ.value("typed", -1.0), effJ.value("pasted", 0.0), effJ.value("secs", 0.0) };
			const std::size_t key = (std::hash<std::string>{}(vis) ^ (std::hash<std::string>{}(effJ.dump()) * 31)) + (rules::Judging() ? 0 : 7);
			if (auto it = cache.find(key); it != cache.end()) return it->second;
			if (cache.size() > 1024) cache.clear();
			Judged j{ rules::EffortChars(vis, e), rules::Craft(vis) };
			cache.emplace(key, j);
			return j;
		}

		std::string Meta()
		{
			json m;
			json lib = json::array();
			{
				const json page = json::parse(GetState().page.empty() ? "{}" : GetState().page, nullptr, false);
				if (page.is_object() && page.contains("lib") && page["lib"].is_array())
					for (const auto& b : page["lib"]) {
						const auto j = Judge(b.value("text", ""), b.contains("eff") ? b["eff"] : json());
						lib.push_back({ { "eff", rules::JsRound(j.eff) }, { "craft", j.craft } });
					}
			}
			m["lib"] = lib;
			json meshes = json::array();
			for (std::uint8_t c = 0; c < 9; ++c) {
				json row = json::array();
				for (std::uint8_t d = 0; d < 6; ++d) row.push_back(pool::CoverModel(c, d));
				meshes.push_back(row);
			}
			m["meshes"] = meshes;
			json items = json::object();
			for (const auto& it : rules::kItems)
				if (auto* f = RE::TESForm::LookupByID(it.formID); f && f->GetName() && *f->GetName()) items[it.key] = f->GetName();
			m["items"] = items;
			m["key"] = { { "dik", overlay::GetMenuKey() }, { "name", overlay::KeyName(overlay::GetMenuKey()) } };
			json vols = json::array(), defs = json::array();
			for (int g = 0; g < 4; ++g) { vols.push_back(Audio::GetVolume(g)); defs.push_back(Audio::DefaultVolume(g)); }
			m["vols"] = vols; m["defs"] = defs;
			m["ui"] = IniFloat("fUIScale", .8f, .7f, 1.2f);
			m["fs"] = IniFloat("fFontScale", .9f, .8f, 1.4f);
			m["judge"] = rules::Judging();
			m["lang"] = tr::Language();
			m["ntr"] = tr::Count();
			{ std::lock_guard lk(g_mtx); m["result"] = g_result; }
			return m.dump();
		}

		// once the page is up and the menu is open: the player's language (once a page load), then the save
		void Push()
		{
			if (!g_domReady) return;
			if (!g_langSent) { Call("hqLang", tr::AllJson()); g_langSent = true; }
			if (!g_open || g_pushed) return;
			g_pushed = true;
			Call("hqMeta", Meta());
			Call("hqBoot", sync::ForPage());   // (the save's state with real gold, materials and the market week)
			std::string tab; { std::lock_guard lk(g_mtx); tab = g_tab; }
			Call("hqOpen", tab);
		}

		void AskUIMode()
		{
			if (!g_api || !g_view || g_open) return;
			std::uint32_t flags = ML::kUIModeFlagNone;   // (the game goes on while you write: only the print run pauses it)
			if (Host(10100)) flags |= ML::kUIModeFlagReclaim;
			if (const auto r = g_api->RequestUIMode(g_view, flags); r != ML::Result::Ok) {
				g_wantOpen = false;
				logger::info("menu page: UI mode refused ({}: {})", static_cast<int>(r), g_api->GetLastErrorMessage(g_mod));
			}
		}

		void OnSave(ML::ViewId, const char* a_arg, void*)
		{
			if (!a_arg) return;
			sync::FromPage(a_arg);
			Call("hqMeta", Meta());   // (a book bound or deleted: its worth by its writing)
		}

		void OnUi(ML::ViewId, const char* a_arg, void*)
		{
			const json j = json::parse(a_arg ? a_arg : "", nullptr, false);
			if (!j.is_object()) return;
			if (j.contains("close")) { Close(); return; }
			if (j.contains("run") && j["run"].is_object()) {   // the press scene, once the page is shut
				g_run = { j["run"].value("book", 0), std::clamp(j["run"].value("n", 1), 1, 20), j["run"].value("pages", 1) };
				{ std::lock_guard lk(g_mtx); g_result.clear(); }
				Close();
				return;
			}
			if (j.contains("snd")) {
				const std::string s = j.value("snd", "");
				if (s == "gold_down") Audio::Gold(false);
				else if (s == "gold_up") Audio::Gold(true);
				else if (s == "bookopen") Audio::Play({ "bookopen_0", .55f, 1.f });
				else if (s == "page") Audio::Take("flip_", .45f, .08f);
				return;
			}
			if (j.value("q", "") == "craft") {
				const auto jd = Judge(j.value("text", ""), j.contains("eff") ? j["eff"] : json());
				Call("hqCraft", json{ { "craft", jd.craft }, { "eff", rules::JsRound(jd.eff) } }.dump());
				return;
			}
			if (j.contains("key")) {
				const int dik = j.value("key", 0);
				if (dik == 0 || (dik > 1 && dik < 256)) overlay::SaveMenuKey(static_cast<std::uint32_t>(dik));   // (0: none)
				Call("hqMeta", Meta());
				return;
			}
			if (j.contains("judge")) { sync::Rejudge(j.value("judge", true)); Call("hqMeta", Meta()); return; }
			if (j.contains("scale") && j["scale"].is_array() && j["scale"].size() >= 2) {
				IniWrite("fUIScale", std::clamp(j["scale"][0].get<float>(), .7f, 1.2f));
				IniWrite("fFontScale", std::clamp(j["scale"][1].get<float>(), .8f, 1.4f));
				return;
			}
			if (j.contains("vol") && j["vol"].is_array() && j["vol"].size() >= 2) {
				const int   g = j["vol"][0].get<int>();
				const float v = std::clamp(j["vol"][1].get<float>(), 0.f, 1.f);
				const bool  fin = j["vol"].size() > 2 && j["vol"][2].get<int>() != 0;
				if (g >= 0 && g < 4) {
					Audio::SetVolume(g, v, fin);
					if (fin) { if (g == 3) Audio::Gold(true); }
				}
				return;
			}
		}

		void OnEvent(const ML::EventData* e, void*)
		{
			if (!e || (e->view && e->view != g_view)) return;
			switch (e->type) {
			case ML::Event::ViewDomReady:
			case ML::Event::ViewReloaded:
				g_domReady = true;
				g_langSent = false;
				g_pushed = false;
				Push();
				break;
			case ML::Event::ViewLoadFailed:
				logger::error("menu page didn't load ({}): the ImGui menu opens instead", e->detail ? e->detail : "");
				g_dead = true;
				break;
			case ML::Event::RenderDead:
				logger::error("Magelight UI turned its overlay off: the ImGui menu opens instead");
				g_dead = true; g_open = false; g_wantOpen = false;
				break;
			case ML::Event::UIModeEntered:
				g_open = true;
				g_wantOpen = false;
				g_pushed = false;
				g_api->ShowView(g_view, true);
				Push();
				logger::info("menu page opened");
				break;
			case ML::Event::UIModeExited:
			case ML::Event::UIModeRefused:
				if (e->type == ML::Event::UIModeRefused) logger::info("menu page: Magelight didn't open it ({})", e->detail ? e->detail : "");
				g_open = false;
				g_wantOpen = false;
				Call("hqOpen", "");
				g_api->ShowView(g_view, false);
				if (g_run.book >= 0) {   // Start printing: the run at the press, in its own scene; the menu comes back with its result
					const Run r = g_run;
					g_run = {};
					SKSE::GetTaskInterface()->AddTask([r] { print::Start(r.book, r.n, r.pages); });
				}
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
			logger::info("Magelight UI isn't installed: the ImGui menu");
			return;
		}
		const std::string page = PagePath();
		if (page.empty()) {
			logger::warn("Magelight UI {} is there, but Data\\Magelight\\Hearthquill\\views\\menu\\index.html isn't: the ImGui menu", g_api->hostVersion);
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
			logger::warn("Magelight UI {}: couldn't register (result {}; needs 1.5.0 or newer): the ImGui menu", g_api->hostVersion, static_cast<int>(r));
			g_api = nullptr;
			return;
		}
		ML::ViewDesc vd{};
		vd.size = sizeof(vd);
		vd.name = "menu";
		vd.htmlPath = page.c_str();
		vd.anchor = ML::Anchor::TopLeft;
		vd.fullscreen = true;
		vd.clickThrough = false;
		vd.startVisible = false;
		vd.layer = ML::Layer::Panel;
		vd.uiScale = 0.0f;
		if (g_api->CreateViewEx(g_mod, &vd, &g_view) != ML::Result::Ok || !g_view) {
			logger::error("Magelight UI: the menu page wasn't made ({}): the ImGui menu", g_api->GetLastErrorMessage(g_mod));
			g_view = 0;
			return;
		}
		g_api->RegisterJSListenerEx(g_view, "hq", &OnSave, nullptr);
		g_api->RegisterJSListenerEx(g_view, "ui", &OnUi, nullptr);
		if (Host(3111)) g_api->SetViewPrepaint(g_view, true);   // (the first open is already painted)
		if (Host(2900)) g_api->SetViewSounds(g_view, "UIJournalOpen", "UIJournalClose");
		// the cursor the game shows (its Interface\cursormenu.swf: a cursor mod's, read on the spot, or the vanilla one
		// the page ships a drawing of) instead of Magelight's arrow, as Hearthsworn's ledger has it
		if (Host(3100) && g_api->QueryCapability("cursor") == 1) {
			GameCursor::Found gc;
			const bool        own = GameCursor::Read(gc);
			ML::CursorDesc    cd{};
			cd.size = sizeof(cd);
			cd.hotspotX = own ? gc.hotX : 1.0f;
			cd.hotspotY = own ? gc.hotY : 1.0f;
			cd.height = own ? gc.height : 58.0f;   // (vanilla: 42 px in a 640x480 movie, placed at 0.62)
			cd.pressShrink = true;
			for (const auto state : { ML::kCursorArrow, ML::kCursorPointer }) {
				cd.state = state;
				cd.imagePath = !own ? "img/cursor.png" : state == ML::kCursorPointer ? gc.pointer.c_str() : gc.arrow.c_str();
				if (const auto r = g_api->SetViewCursor(g_view, &cd); r != ML::Result::Ok) {
					logger::info("menu page: the game's cursor wasn't taken ({}): Magelight's arrow", g_api->GetLastErrorMessage(g_mod));
					break;
				}
			}
		}
		logger::info("Magelight UI {}: the menu is its page", g_api->hostVersion);
	}

	bool Available() { return g_api && g_view && !g_dead; }
	bool IsOpen() { return Available() && (g_open || g_wantOpen); }

	void Open(std::string_view tab)
	{
		if (!Available()) return;
		{ std::lock_guard lk(g_mtx); g_tab = tab; }
		if (g_open) {   // already open: just the tab
			SKSE::GetTaskInterface()->AddTask([] { std::string t; { std::lock_guard lk(g_mtx); t = g_tab; } Call("hqOpen", t); });
			return;
		}
		g_wantOpen = true;
		SKSE::GetTaskInterface()->AddTask([] { AskUIMode(); });
	}

	void Close()
	{
		if (!g_api || !g_mod) return;
		if (!g_open && g_wantOpen && Host(10100) && g_api->CancelUIModeRequest(g_mod) == ML::Result::Ok) { g_wantOpen = false; return; }
		if (g_open) g_api->ReleaseUIMode(g_mod);
		g_wantOpen = false;
	}

	void SetResult(const std::string& r) { std::lock_guard lk(g_mtx); g_result = r; }
}
