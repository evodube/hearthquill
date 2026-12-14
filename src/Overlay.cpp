// The ImGui overlay: Present hook, input hook, fonts, theme, textures. The plumbing follows Hearthsworn's classic ledger
// (src/Overlay.cpp there), which has been through players' setups: the input dispatch hook, keys read back from Windows so
// none stick, the game paused and its controls off while the menu is open.
#include "Overlay.h"
#include "WebMenu.h"
#include "Hub.h"
#include "Sync.h"

#include "Book.h"
#include "Menu.h"
#include "Print.h"
#include "lab/Overlay.h"
#include "lab/Render3D.h"

#include <d3d11.h>
#include <dxgi.h>
#include <wincodec.h>

#define IMGUI_DEFINE_MATH_OPERATORS
#include <imgui.h>
#include <imgui_impl_dx11.h>

namespace hq::overlay
{
	namespace
	{
		struct InputMsg
		{
			enum class Kind { MouseMove, MouseButton, Wheel, Key, Char } kind;
			float    x = 0, y = 0;
			int      button = 0;
			ImGuiKey key = ImGuiKey_None;
			bool     down = false;
		};
		std::mutex            g_inputMtx;
		std::vector<InputMsg> g_input;

		std::atomic<bool>          g_open{ false }, g_wantOpen{ false }, g_resetKeys{ false };
		std::atomic<bool>          g_lab{ false };   // the print run's scene is up: its view under the interface
		std::atomic<std::uint32_t> g_menuKey{ 0x40 };
		std::atomic<bool>          g_menuKeyOn{ true };  // false while Hearthhub's launcher has the menu key (it only closes the menu then)
		std::atomic<bool>          g_binding{ false };   // Settings' "Change": the next key pressed is the menu key
		std::atomic<ULONGLONG>     g_bindAt{ 0 };        // (a key not pressed within 10 s cancels it)
		std::mutex                 g_tabMtx;
		std::string                g_wantTab = "desk";

		IDXGISwapChain*      g_sc = nullptr;
		ID3D11Device*        g_dev = nullptr;
		ID3D11DeviceContext* g_ctx = nullptr;
		HWND                 g_hwnd = nullptr;
		bool                 g_ready = false, g_failed = false, g_centerMouse = true;
		float                g_mouseX = 0, g_mouseY = 0;
		std::atomic<float>   g_backW{ 1920 }, g_backH{ 1080 };
		std::chrono::steady_clock::time_point g_lastFrame{};
		Fonts g_fonts;
		RunFonts g_run;
		float g_ui = 1.f;

		using PresentFn = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain*, UINT, UINT);
		PresentFn g_present = nullptr;
		using DispatchFn = void (*)(RE::BSTEventSource<RE::InputEvent*>*, RE::InputEvent* const*);
		DispatchFn g_dispatch = nullptr;

		std::filesystem::path Root()
		{
			wchar_t buf[MAX_PATH]{};
			GetModuleFileNameW(nullptr, buf, MAX_PATH);
			return std::filesystem::path(buf).parent_path() / L"Data" / L"SKSE" / L"Plugins" / L"Hearthquill";
		}

		// ---------------------------------------------------------------- input
		wchar_t KeyToChar(std::uint32_t dik, bool shift, bool altGr)
		{
			const UINT sc = (dik & 0x7F) | ((dik & 0x80) ? 0xE000u : 0u);
			HKL        layout = ::GetKeyboardLayout(::GetWindowThreadProcessId(::GetForegroundWindow(), nullptr));
			const UINT vk = ::MapVirtualKeyExW(sc, MAPVK_VSC_TO_VK_EX, layout);
			if (!vk) return 0;
			BYTE st[256]{};
			if (shift) st[VK_SHIFT] = st[VK_LSHIFT] = 0x80;
			if (::GetKeyState(VK_CAPITAL) & 1) st[VK_CAPITAL] = 0x01;
			if (altGr) st[VK_CONTROL] = st[VK_LCONTROL] = st[VK_MENU] = st[VK_RMENU] = 0x80;
			wchar_t   out[8]{};
			const int n = ::ToUnicodeEx(vk, sc, st, out, 8, 0x4, layout);
			return (n == 1 && out[0] >= 0x20 && out[0] != 0x7F) ? out[0] : 0;
		}

		ImGuiKey KeyToImGui(std::uint32_t dik)
		{
			switch (dik) {
			case 0x01: return ImGuiKey_Escape;
			case 0xCB: return ImGuiKey_LeftArrow;
			case 0xCD: return ImGuiKey_RightArrow;
			case 0xC8: return ImGuiKey_UpArrow;
			case 0xD0: return ImGuiKey_DownArrow;
			case 0xC9: return ImGuiKey_PageUp;
			case 0xD1: return ImGuiKey_PageDown;
			case 0x0E: return ImGuiKey_Backspace;
			case 0xD3: return ImGuiKey_Delete;
			case 0x1C: return ImGuiKey_Enter;
			case 0x9C: return ImGuiKey_KeypadEnter;
			case 0xC7: return ImGuiKey_Home;
			case 0xCF: return ImGuiKey_End;
			case 0x0F: return ImGuiKey_Tab;
			case 0x1E: return ImGuiKey_A;
			case 0x30: return ImGuiKey_B;
			case 0x2E: return ImGuiKey_C;
			case 0x17: return ImGuiKey_I;
			case 0x1F: return ImGuiKey_S;
			case 0x2F: return ImGuiKey_V;
			case 0x2D: return ImGuiKey_X;
			case 0x15: return ImGuiKey_Y;
			case 0x2C: return ImGuiKey_Z;
			default: return ImGuiKey_None;
			}
		}

		void Push(const InputMsg& m)
		{
			std::lock_guard lk(g_inputMtx);
			if (g_input.size() < 1024) g_input.push_back(m);
		}

		bool GameMenuBlocks()
		{
			auto* ui = RE::UI::GetSingleton();
			return !ui || ui->GameIsPaused() || ui->IsMenuOpen(RE::DialogueMenu::MENU_NAME) || ui->IsMenuOpen(RE::Console::MENU_NAME) ||
			       ui->IsMenuOpen(RE::MainMenu::MENU_NAME) || ui->IsMenuOpen(RE::LoadingMenu::MENU_NAME);
		}

		void HandleInput(RE::InputEvent* const* a_ev)
		{
			if (!a_ev) return;
			for (auto* e = *a_ev; e; e = e->next) {
				if (e->GetEventType() == RE::INPUT_EVENT_TYPE::kMouseMove) {
					if (g_open) {
						auto* mm = static_cast<RE::MouseMoveEvent*>(e);
						Push({ InputMsg::Kind::MouseMove, static_cast<float>(mm->mouseInputX), static_cast<float>(mm->mouseInputY) });
					}
					continue;
				}
				auto* btn = e->AsButtonEvent();
				if (!btn) continue;
				const auto code = btn->GetIDCode();
				const bool down = btn->IsDown(), up = btn->IsUp();
				if (!down && !up) continue;
				const bool keyboard = e->GetDevice() == RE::INPUT_DEVICE::kKeyboard;
				if (keyboard) {
					// changing the hotkey (from the Settings tab or SKSE Menu Framework's page): the next key down becomes it
					// (Esc cancels); nothing else sees that press
					if (g_binding && ::GetTickCount64() - g_bindAt > 10000) g_binding = false;
					if (g_binding) {
						if (down) {
							if (code != 0x01) SaveMenuKey(code);
							g_binding = false;
						}
						continue;
					}
					if (webmenu::IsOpen()) continue;   // the Magelight page has the keys (it closes itself on the hotkey, unless typing)
					const bool typing = g_open && ImGui::GetCurrentContext() && ImGui::GetIO().WantTextInput;
					if (down && code == g_menuKey && !typing && !g_lab) {   // the menu key opens and closes the menu
						// (once a press: a key seen twice - another plugin handing it on again - doesn't close what it opened)
						static ULONGLONG s_last = 0;
						const ULONGLONG now = ::GetTickCount64();
						if (now - s_last < 250) continue;
						s_last = now;
						if (g_open || g_wantOpen) Close();
						else if (g_menuKeyOn && !GameMenuBlocks()) Open("desk");   // (the Magelight page, if it's there)
						continue;
					}
					if (!g_open) continue;
					if (code == 0x2A || code == 0x36) { InputMsg m{ InputMsg::Kind::Key }; m.key = ImGuiMod_Shift; m.down = down; Push(m); }
					if (code == 0x1D || code == 0x9D) { InputMsg m{ InputMsg::Kind::Key }; m.key = ImGuiMod_Ctrl; m.down = down; Push(m); }
					if (const ImGuiKey key = KeyToImGui(code); key != ImGuiKey_None) { InputMsg m{ InputMsg::Kind::Key }; m.key = key; m.down = down; Push(m); }
					const bool ctrl = (::GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0, alt = (::GetAsyncKeyState(VK_MENU) & 0x8000) != 0;
					const bool shift = (::GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
					const bool altGr = (::GetAsyncKeyState(VK_RMENU) & 0x8000) != 0 || (ctrl && alt);
					if (down && (!ctrl || altGr))
						if (const wchar_t c = KeyToChar(code, shift, altGr)) { InputMsg m{ InputMsg::Kind::Char }; m.button = c; Push(m); }
				} else if (e->GetDevice() == RE::INPUT_DEVICE::kMouse && g_open) {
					using MouseKey = RE::BSWin32MouseDevice::Key;
					if (code == MouseKey::kWheelUp || code == MouseKey::kWheelDown) {
						if (down) { InputMsg m{ InputMsg::Kind::Wheel }; m.y = code == MouseKey::kWheelUp ? 1.f : -1.f; Push(m); }
					} else if (code <= 4) {
						InputMsg m{ InputMsg::Kind::MouseButton }; m.button = static_cast<int>(code); m.down = down; Push(m);
					}
				}
			}
		}

		// Other plugins hook the same call to see keys (Hearthsworn, Hearthshop and others): whoever hooks last is called
		// first, so a hotkey mod hooked after us saw keys typed into the book and popped its own menu up. On every open
		// the hook is checked and, if someone wrapped it since, wrapped again so we're outermost; an older copy of us
		// further down the chain just passes events on.
		thread_local int t_depth = 0;
		std::uintptr_t g_hookAt = 0, g_hookDest = 0;
		std::uintptr_t CallDest(std::uintptr_t at) { return at + 5 + *reinterpret_cast<const std::int32_t*>(at + 1); }
		void DispatchHook(RE::BSTEventSource<RE::InputEvent*>* a_src, RE::InputEvent* const* a_ev);
		std::vector<DispatchFn> g_inner;   // what each copy of the hook calls next, newest last
		template <int N>
		void DispatchN(RE::BSTEventSource<RE::InputEvent*>* a_src, RE::InputEvent* const* a_ev);
		void Outermost();

		void DispatchHook(RE::BSTEventSource<RE::InputEvent*>* a_src, RE::InputEvent* const* a_ev)
		{
			// (an older copy, once we've wrapped again: only the outermost handles keys, whenever it's called - a plugin
			// between may call on to us later, outside the outer copy's call)
			if (t_depth > 0 || !g_inner.empty()) { g_dispatch(a_src, a_ev); return; }
			++t_depth;
			HandleInput(a_ev);
			if (g_open || g_wantOpen) {   // the game (and other mods' hotkeys) get nothing while the menu is open
				static RE::InputEvent* s_none[1] = { nullptr };
				s_none[0] = nullptr;
				g_dispatch(a_src, s_none);
				--t_depth;
				return;
			}
			g_dispatch(a_src, a_ev);
			--t_depth;
		}
		// each re-hook gets its own entry, calling on to whatever it wrapped; only the outermost one handles input
		template <int N>
		void DispatchN(RE::BSTEventSource<RE::InputEvent*>* a_src, RE::InputEvent* const* a_ev)
		{
			const DispatchFn next = g_inner[N];
			if (t_depth > 0 || static_cast<std::size_t>(N) + 1 != g_inner.size()) { next(a_src, a_ev); return; }
			++t_depth;
			HandleInput(a_ev);
			if (g_open || g_wantOpen) {
				static RE::InputEvent* s_none[1] = { nullptr };
				s_none[0] = nullptr;
				next(a_src, s_none);
			} else next(a_src, a_ev);
			--t_depth;
		}
		using Entry = void (*)(RE::BSTEventSource<RE::InputEvent*>*, RE::InputEvent* const*);
		constexpr Entry kEntries[8] = { &DispatchN<0>, &DispatchN<1>, &DispatchN<2>, &DispatchN<3>, &DispatchN<4>, &DispatchN<5>, &DispatchN<6>, &DispatchN<7> };
		void Outermost()
		{
			if (!g_hookAt || CallDest(g_hookAt) == g_hookDest || g_inner.size() >= 8) return;
			const auto n = g_inner.size();
			g_inner.push_back(nullptr);
			g_inner[n] = reinterpret_cast<DispatchFn>(SKSE::GetTrampoline().write_call<5>(g_hookAt, kEntries[n]));
			g_hookDest = CallDest(g_hookAt);
			logger::info("input hook: another plugin had wrapped it since; wrapped again (copy {}) so the menu sees keys first", n + 1);
		}

		bool InstallInputHook()
		{
			// BSInputDeviceManager: the SendEvent call inside the input polling function (SE 67315, AE 68617), as Hearthsworn
			REL::Relocation<std::uintptr_t> target{ RELOCATION_ID(67315, 68617), 0x7B };
			if (*reinterpret_cast<const std::uint8_t*>(target.address()) != 0xE8) {
				logger::error("input hook: no call where expected; the menu can't take input");
				return false;
			}
			SKSE::AllocTrampoline(32 + 8 * 16);
			g_dispatch = reinterpret_cast<DispatchFn>(SKSE::GetTrampoline().write_call<5>(target.address(), &DispatchHook));
			g_hookAt = target.address(); g_hookDest = CallDest(g_hookAt);
			g_inner.reserve(8);
			return g_dispatch != nullptr;
		}

		void DrainInput()
		{
			std::vector<InputMsg> msgs;
			{
				std::lock_guard lk(g_inputMtx);
				msgs.swap(g_input);
			}
			auto& io = ImGui::GetIO();
			if (g_resetKeys.exchange(false)) {
				// every key and button up, now: one held when it closed (the Esc that closed it, its release never seen)
				// was still down, and the long gap read as holding it - its repeat closed the menu again as it opened
				io.ClearEventsQueue();
				io.ClearInputKeys();
				io.AddFocusEvent(false); io.AddFocusEvent(true);
				for (int b = 0; b < 5; ++b) io.AddMouseButtonEvent(b, false);
			}
			// buttons and modifiers as Windows has them now: a release the game never saw can't leave one stuck
			static constexpr int kVk[3] = { VK_LBUTTON, VK_RBUTTON, VK_MBUTTON };
			const bool           swapped = ::GetSystemMetrics(SM_SWAPBUTTON) != 0;
			for (int b = 0; b < 3; ++b)
				if (io.MouseDown[b] && !(::GetAsyncKeyState(swapped && b < 2 ? kVk[1 - b] : kVk[b]) & 0x8000)) io.AddMouseButtonEvent(b, false);
			if (io.KeyCtrl && !(::GetAsyncKeyState(VK_CONTROL) & 0x8000)) io.AddKeyEvent(ImGuiMod_Ctrl, false);
			if (io.KeyShift && !(::GetAsyncKeyState(VK_SHIFT) & 0x8000)) io.AddKeyEvent(ImGuiMod_Shift, false);
			for (const auto& m : msgs) {
				switch (m.kind) {
				case InputMsg::Kind::MouseMove:
					g_mouseX = std::clamp(g_mouseX + m.x, 0.f, io.DisplaySize.x - 1);
					g_mouseY = std::clamp(g_mouseY + m.y, 0.f, io.DisplaySize.y - 1);
					io.AddMousePosEvent(g_mouseX, g_mouseY);
					break;
				case InputMsg::Kind::MouseButton: io.AddMouseButtonEvent(m.button, m.down); break;
				case InputMsg::Kind::Wheel: io.AddMouseWheelEvent(0, m.y); break;
				case InputMsg::Kind::Key: io.AddKeyEvent(m.key, m.down); break;
				case InputMsg::Kind::Char: io.AddInputCharacterUTF16(static_cast<ImWchar16>(m.button)); break;
				}
			}
		}

		// ---------------------------------------------------------------- open / close
		void ApplyOpen(bool a_open)
		{
			if (a_open) Outermost();
			if (g_open == a_open) return;
			g_open = a_open;
			g_wantOpen = a_open;
			g_resetKeys = true;
			if (a_open) { g_centerMouse = true; g_lastFrame = {}; }   // (its first frame a frame, not the whole time it was shut)
			using UEFlag = RE::ControlMap::UEFlag;
			constexpr auto blocked = static_cast<UEFlag>(
				static_cast<std::uint32_t>(UEFlag::kMovement) | static_cast<std::uint32_t>(UEFlag::kLooking) |
				static_cast<std::uint32_t>(UEFlag::kActivate) | static_cast<std::uint32_t>(UEFlag::kMenu) |
				static_cast<std::uint32_t>(UEFlag::kFighting) | static_cast<std::uint32_t>(UEFlag::kJumping) |
				static_cast<std::uint32_t>(UEFlag::kSneaking) | static_cast<std::uint32_t>(UEFlag::kWheelZoom) |
				static_cast<std::uint32_t>(UEFlag::kPOVSwitch));
			if (auto* cm = RE::ControlMap::GetSingleton()) cm->ToggleControls(blocked, !a_open, false);
			// the game goes on while you write, bind and sell (your controls are held, the world isn't): only the print run
			// pauses it, in the scene's own menu
			if (!g_lab) {
				if (a_open) {
					std::string tab;
					{ std::lock_guard lk(g_tabMtx); tab = g_wantTab; }
					menu::OnOpen(tab);
				} else menu::OnClose();
			}
			logger::info("menu {}", a_open ? "opened" : "closed");
		}

		// ---------------------------------------------------------------- look: the preview's palette and fonts
		ImVec4 Hex(std::uint32_t rgb, float a = 1) { return { ((rgb >> 16) & 255) / 255.f, ((rgb >> 8) & 255) / 255.f, (rgb & 255) / 255.f, a }; }

		void Theme()
		{
			auto& s = ImGui::GetStyle();
			s.WindowRounding = s.FrameRounding = s.ChildRounding = s.PopupRounding = s.ScrollbarRounding = s.GrabRounding = 0;
			s.WindowBorderSize = s.FrameBorderSize = 1;
			s.WindowPadding = { 22, 18 };
			s.FramePadding = { 12, 7 };
			s.ItemSpacing = { 10, 9 };
			auto* c = s.Colors;
			c[ImGuiCol_WindowBg] = Hex(0x17110c);                 // --bg
			c[ImGuiCol_ChildBg] = Hex(0x0c0906, .72f);           // --panel
			c[ImGuiCol_PopupBg] = Hex(0x1d150e);
			c[ImGuiCol_Border] = Hex(0xece2ce, .28f);             // --line
			c[ImGuiCol_Text] = Hex(0xece2ce);                     // --ink
			c[ImGuiCol_TextDisabled] = Hex(0xa89a82);             // --dim
			c[ImGuiCol_FrameBg] = Hex(0x0c0906, .8f);
			c[ImGuiCol_FrameBgHovered] = Hex(0x2a1f14);
			c[ImGuiCol_FrameBgActive] = Hex(0x3a2a1a);            // --pink
			c[ImGuiCol_Button] = Hex(0xd8b46a, .10f);            // .btn
			c[ImGuiCol_ButtonHovered] = Hex(0xd8b46a, .22f);
			c[ImGuiCol_ButtonActive] = Hex(0xd8b46a, .35f);
			c[ImGuiCol_Header] = Hex(0xd8b46a, .18f);
			c[ImGuiCol_HeaderHovered] = Hex(0xd8b46a, .26f);
			c[ImGuiCol_HeaderActive] = Hex(0xd8b46a, .34f);
			c[ImGuiCol_CheckMark] = c[ImGuiCol_SliderGrab] = Hex(0xd8b46a);
			c[ImGuiCol_Separator] = Hex(0xece2ce, .28f);
			c[ImGuiCol_ScrollbarBg] = Hex(0, 0);
			c[ImGuiCol_ScrollbarGrab] = Hex(0xd8b46a, .3f);
			c[ImGuiCol_TextSelectedBg] = Hex(0xd8b46a, .35f);
			c[ImGuiCol_TableHeaderBg] = Hex(0xd8b46a, .10f);     // tables in the theme, not ImGui's grey
			c[ImGuiCol_TableRowBgAlt] = Hex(0xece2ce, .03f);
			c[ImGuiCol_TableBorderLight] = Hex(0xece2ce, .12f);
			c[ImGuiCol_TableBorderStrong] = Hex(0xece2ce, .28f);
		}

		// letters our fonts don't have - a translation's (Chinese, Japanese, Korean, Cyrillic, Greek...): merged in from a font
		// on the player's Windows, only the ones the translation uses (Chinese, Japanese and Korean whole common sets
		// for the menu's own font, so the fallback menu's editor can take them too)
		ImVector<ImWchar> g_extraRanges, g_extraRangesBig;
		std::string       g_extraFont;
		void ExtraLetters()
		{
			if (!tr::Count()) tr::Load();   // (the language's file: the fonts are made before the game's data loads)
			ImFontGlyphRangesBuilder b, big;
			bool any = false, cjk = false;
			tr::EachText([&](const std::string& t) {
				for (std::size_t i = 0; i < t.size();) {
					const unsigned char l = static_cast<unsigned char>(t[i]);
					const int n = l < 0x80 ? 1 : l >= 0xF0 ? 4 : l >= 0xE0 ? 3 : l >= 0xC0 ? 2 : 1;
					unsigned int c = n == 1 ? l : l & (0x7F >> n);
					for (int k = 1; k < n && i + k < t.size(); ++k) c = (c << 6) | (static_cast<unsigned char>(t[i + k]) & 0x3F);
					i += n;
					if (c > 0x24F && !(c >= 0x2010 && c <= 0x2027) && c != 0x2212 && c < 0x10000) {
						b.AddChar(static_cast<ImWchar>(c)); big.AddChar(static_cast<ImWchar>(c)); any = true;
						cjk = cjk || (c >= 0x2E80 && c <= 0x9FFF) || (c >= 0xAC00 && c <= 0xD7AF);
					}
				}
			});
			const std::string& lang = tr::Language();
			auto& io = ImGui::GetIO();
			// Greek and Cyrillic always (Russian, Ukrainian... book titles and text in the print run and the fallback menu)
			static const ImWchar kGreekCyrillic[] = { 0x0370, 0x03FF, 0x0400, 0x052F, 0 };
			b.AddRanges(kGreekCyrillic); big.AddRanges(kGreekCyrillic); any = true;
			if (lang == "chinese") { big.AddRanges(io.Fonts->GetGlyphRangesChineseSimplifiedCommon()); any = cjk = true; }
			else if (lang == "japanese") { big.AddRanges(io.Fonts->GetGlyphRangesJapanese()); any = cjk = true; }
			else if (lang == "korean") { big.AddRanges(io.Fonts->GetGlyphRangesKorean()); any = cjk = true; }
			if (!any) return;
			b.BuildRanges(&g_extraRanges);
			big.BuildRanges(&g_extraRangesBig);
			wchar_t win[MAX_PATH]{};
			GetWindowsDirectoryW(win, MAX_PATH);
			const auto fonts = std::filesystem::path(win) / L"Fonts";
			const std::vector<const wchar_t*> pick = !cjk ? std::vector<const wchar_t*>{ L"segoeui.ttf", L"arial.ttf" }
				: lang == "japanese" ? std::vector<const wchar_t*>{ L"YuGothM.ttc", L"meiryo.ttc", L"msgothic.ttc", L"msyh.ttc" }
				: lang == "korean"   ? std::vector<const wchar_t*>{ L"malgun.ttf", L"gulim.ttc", L"msyh.ttc" }
				                     : std::vector<const wchar_t*>{ L"msyh.ttc", L"msyh.ttf", L"simsun.ttc", L"msjh.ttc", L"YuGothM.ttc" };
			std::error_code ec;
			for (const auto* f : pick)
				if (std::filesystem::exists(fonts / f, ec)) { g_extraFont = (fonts / f).string(); break; }
			if (g_extraFont.empty()) logger::warn("translation: no Windows font with its letters found");
			else logger::info("translation: its letters from {}", g_extraFont);
		}

		void LoadFonts()
		{
			auto& io = ImGui::GetIO();
			const auto dir = Root() / L"Fonts";
			ExtraLetters();
			auto load = [&](const wchar_t* f, float px, bool big = false) -> ImFont* {
				const auto p = (dir / f).string();
				std::error_code ec;
				if (!std::filesystem::exists(dir / f, ec)) { logger::warn("font missing: {}", p); return nullptr; }
				static const ImWchar ranges[] = { 0x0020, 0x024F, 0x2010, 0x2027, 0x2190, 0x2193, 0x2212, 0x2212, 0 };   // Latin (Western and Central European), punctuation, arrows
				ImFont* font = io.Fonts->AddFontFromFileTTF(p.c_str(), px, nullptr, ranges);
				if (font && !g_extraFont.empty()) {   // the translation's other letters, in the same size
					ImFontConfig cfg;
					cfg.MergeMode = true;
					cfg.OversampleH = 1;
					io.Fonts->AddFontFromFileTTF(g_extraFont.c_str(), px, &cfg, (big ? g_extraRangesBig : g_extraRanges).Data);
				}
				return font;
			};
			g_fonts.ui = load(L"BarlowCondensed-Medium.ttf", 19, true);
			if (!g_fonts.ui) g_fonts.ui = io.Fonts->AddFontDefault();
			g_fonts.uiBig = load(L"BarlowCondensed-SemiBold.ttf", 24);
			g_fonts.head = load(L"Cinzel-SemiBold.ttf", 22);
			g_fonts.headBig = load(L"Cinzel-SemiBold.ttf", 34);
			g_fonts.book = load(L"IMFellEnglish-Regular.ttf", 30, true);        // drawn at 15px and up: loaded large for sharp text
			book::SetEm(book::EmFactorOf((dir / L"IMFellEnglish-Regular.ttf").string().c_str()));   // CSS em -> ImGui size
			g_fonts.bookItalic = load(L"IMFellEnglish-Italic.ttf", 30);
			io.FontDefault = g_fonts.ui;
			// the run's, at the screen's size
			DXGI_SWAP_CHAIN_DESC d{};
			if (g_sc && SUCCEEDED(g_sc->GetDesc(&d)) && d.BufferDesc.Height) g_ui = (std::max)(.6f, d.BufferDesc.Height / 1080.f) * .8f;   // the run's interface at 80%, as Hearthenchant's
			auto run = [&](const wchar_t* f, float px) { ImFont* r = load(f, px * g_ui); return r ? r : g_fonts.ui; };
			g_run.g13 = run(L"BarlowCondensed-Medium.ttf", 13); g_run.g15 = run(L"BarlowCondensed-Medium.ttf", 15);
			g_run.g16 = run(L"BarlowCondensed-Medium.ttf", 16); g_run.g17 = run(L"BarlowCondensed-Medium.ttf", 17);
			g_run.g18 = run(L"BarlowCondensed-Medium.ttf", 18); g_run.g19 = run(L"BarlowCondensed-Medium.ttf", 19);
			g_run.g21 = run(L"BarlowCondensed-Medium.ttf", 21); g_run.g30 = run(L"BarlowCondensed-SemiBold.ttf", 30);
			g_run.g46 = run(L"BarlowCondensed-Medium.ttf", 46);
		}

		bool InitImGui()
		{
			IMGUI_CHECKVERSION();
			ImGui::CreateContext();
			auto& io = ImGui::GetIO();
			io.IniFilename = nullptr;
			io.LogFilename = nullptr;
			io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
			Theme();
			LoadFonts();
			return ImGui_ImplDX11_Init(g_dev, g_ctx) && ImGui_ImplDX11_CreateDeviceObjects();
		}

		// ---------------------------------------------------------------- textures (WIC)
		struct Tex { ID3D11ShaderResourceView* srv = nullptr; int w = 0, h = 0; };
		std::unordered_map<std::string, Tex> g_tex;

		Tex LoadPng(const std::filesystem::path& p)
		{
			Tex t;
			IWICImagingFactory*    f = nullptr;
			IWICBitmapDecoder*     dec = nullptr;
			IWICBitmapFrameDecode* fr = nullptr;
			IWICFormatConverter*   cv = nullptr;
			if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&f)))) return t;
			if (SUCCEEDED(f->CreateDecoderFromFilename(p.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnLoad, &dec)) &&
				SUCCEEDED(dec->GetFrame(0, &fr)) && SUCCEEDED(f->CreateFormatConverter(&cv)) &&
				SUCCEEDED(cv->Initialize(fr, GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom))) {
				UINT w = 0, h = 0;
				cv->GetSize(&w, &h);
				std::vector<std::uint8_t> px(static_cast<std::size_t>(w) * h * 4);
				if (SUCCEEDED(cv->CopyPixels(nullptr, w * 4, static_cast<UINT>(px.size()), px.data()))) {
					D3D11_TEXTURE2D_DESC d{};
					d.Width = w; d.Height = h; d.MipLevels = 1; d.ArraySize = 1; d.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
					d.SampleDesc.Count = 1; d.Usage = D3D11_USAGE_DEFAULT; d.BindFlags = D3D11_BIND_SHADER_RESOURCE;
					D3D11_SUBRESOURCE_DATA sd{ px.data(), w * 4, 0 };
					ID3D11Texture2D* tex = nullptr;
					if (SUCCEEDED(g_dev->CreateTexture2D(&d, &sd, &tex))) {
						g_dev->CreateShaderResourceView(tex, nullptr, &t.srv);
						tex->Release();
						t.w = static_cast<int>(w); t.h = static_cast<int>(h);
					}
				}
			}
			if (cv) cv->Release();
			if (fr) fr->Release();
			if (dec) dec->Release();
			f->Release();
			return t;
		}

		// ---------------------------------------------------------------- Present
		void OnPresent(IDXGISwapChain* sc)
		{
			if (!g_sc) {
				DXGI_SWAP_CHAIN_DESC desc{};
				if (FAILED(sc->GetDesc(&desc)) || FAILED(sc->GetDevice(__uuidof(ID3D11Device), reinterpret_cast<void**>(&g_dev))) || !g_dev) return;
				g_dev->GetImmediateContext(&g_ctx);
				g_sc = sc;
				g_hwnd = desc.OutputWindow;
			}
			if (sc != g_sc) return;
			{   // every few seconds, out of the menus: copies a day on merchants' shelves are bought and read (game thread)
				static auto s_next = std::chrono::steady_clock::now();
				if (const auto now = std::chrono::steady_clock::now(); now >= s_next && !g_open && !g_wantOpen && !g_lab && !webmenu::IsOpen()) {
					s_next = now + std::chrono::seconds(10);
					if (auto* t = SKSE::GetTaskInterface()) t->AddTask([] { sync::CheckReaders(); });
				}
			}
			if (g_wantOpen != g_open) ApplyOpen(g_wantOpen);
			{   // the run's scene went away with the window still up: the menu comes back, reloaded (its result in)
				static bool s_wasLab = false;
				if (s_wasLab && !g_lab && g_open) { std::string tab; { std::lock_guard lk(g_tabMtx); tab = g_wantTab; } menu::OnOpen(tab); }
				s_wasLab = g_lab;
			}
			if (!g_open || g_failed) {
				std::lock_guard lk(g_inputMtx);
				g_input.clear();
				return;
			}
			if (!g_ready) {
				CoInitializeEx(nullptr, COINIT_MULTITHREADED);
				if (!InitImGui()) { g_failed = true; logger::error("ImGui failed to start"); ApplyOpen(false); return; }
				g_ready = true;
			}
			ID3D11Texture2D* back = nullptr;
			if (FAILED(sc->GetBuffer(0, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&back))) || !back) return;
			D3D11_TEXTURE2D_DESC bd{};
			back->GetDesc(&bd);
			auto& io = ImGui::GetIO();
			io.DisplaySize = { static_cast<float>(bd.Width), static_cast<float>(bd.Height) };
			g_backW = io.DisplaySize.x; g_backH = io.DisplaySize.y;
			const auto now = std::chrono::steady_clock::now();
			io.DeltaTime = g_lastFrame.time_since_epoch().count() ? std::clamp(std::chrono::duration<float>(now - g_lastFrame).count(), .001f, .5f) : 1 / 60.f;
			g_lastFrame = now;
			if (g_centerMouse) {
				g_centerMouse = false;
				g_mouseX = io.DisplaySize.x / 2; g_mouseY = io.DisplaySize.y / 2;
				io.AddMousePosEvent(g_mouseX, g_mouseY);
			}
			DrainInput();
			io.MouseDrawCursor = !g_lab;   // the run draws its own pointer and crosshair
			if (g_lab) Render3D::Draw(sc, g_dev, g_ctx);   // the print run's scene, under the interface
			ImGui_ImplDX11_NewFrame();
			ImGui::NewFrame();
			if (g_lab) {
				print::Input(io.MousePos.x, io.MousePos.y, io.MouseDown[0] && !io.WantCaptureMouse);
				print::DrawHud();
			} else if (!menu::Draw()) g_wantOpen = false;   // closed from inside (Esc / the close button)
			ImGui::Render();
			ID3D11RenderTargetView* rtv = nullptr;
			if (SUCCEEDED(g_dev->CreateRenderTargetView(back, nullptr, &rtv))) {
				g_ctx->OMSetRenderTargets(1, &rtv, nullptr);
				ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
				rtv->Release();
			}
			back->Release();
		}

		HRESULT STDMETHODCALLTYPE HookedPresent(IDXGISwapChain* sc, UINT sync, UINT flags)
		{
			static bool s_dead = false;
			if (!s_dead) {
				__try { OnPresent(sc); } __except (EXCEPTION_EXECUTE_HANDLER) { s_dead = true; }
			}
			return g_present(sc, sync, flags);
		}

		bool InstallPresentHook()
		{
			auto* r = RE::BSGraphics::Renderer::GetSingleton();
			auto* sc = r ? reinterpret_cast<IDXGISwapChain*>(r->GetRuntimeData().renderWindows[0].swapChain) : nullptr;
			if (!sc) return false;
			auto** vt = *reinterpret_cast<void***>(sc);
			DWORD   old = 0;
			if (!::VirtualProtect(&vt[8], sizeof(void*), PAGE_EXECUTE_READWRITE, &old)) return false;
			g_present = reinterpret_cast<PresentFn>(vt[8]);
			vt[8] = reinterpret_cast<void*>(&HookedPresent);
			::VirtualProtect(&vt[8], sizeof(void*), old, &old);
			return true;
		}
	}

	void SetLab(bool on)
	{
		g_lab = on;
		g_wantOpen = on;
		if (!on) { std::lock_guard lk(g_inputMtx); g_input.clear(); }
	}

	void BackSize(float& w, float& h)
	{
		w = g_backW; h = g_backH;   // as the last frame had it
	}

	bool Install()
	{
		const bool p = InstallPresentHook(), i = InstallInputHook();
		logger::info("overlay: Present hook {}, input hook {}", p ? "on" : "FAILED", i ? "on" : "FAILED");
		return p && i;
	}

	void Open(std::string_view tab)
	{
		if (!g_lab && webmenu::Available()) { webmenu::Open(tab); return; }   // Magelight UI's page, in the Dear Diary look
		{ std::lock_guard lk(g_tabMtx); g_wantTab = tab; }
		g_wantOpen = true;
	}
	void Close() { webmenu::Close(); g_wantOpen = false; }
	bool IsOpen() { return g_open || g_wantOpen || webmenu::IsOpen(); }
	bool LauncherOpen()
	{
		if (IsOpen()) return true;
		if (g_lab || GameMenuBlocks()) {
			logger::info("Hearthhub: the menu can't open now (the print run is up, or a game menu / conversation is)");
			return false;
		}
		Open("desk");
		return true;
	}
	void SetMenuKeyEnabled(bool on)
	{
		if (g_menuKeyOn.exchange(on) != on) logger::info("menu key {}", on ? "opens the menu again" : "handed to Hearthhub (it only closes the menu now)");
	}
	bool MenuKeyEnabled() { return g_menuKeyOn; }
	void SetMenuKey(std::uint32_t dik) { g_menuKey = dik; }
	std::uint32_t GetMenuKey() { return g_menuKey; }
	void StartBind() { g_bindAt = ::GetTickCount64(); g_binding = true; }
	void CancelBind() { g_binding = false; }
	bool IsBinding()
	{
		if (g_binding && ::GetTickCount64() - g_bindAt > 10000) g_binding = false;
		return g_binding;
	}
	void SaveMenuKey(std::uint32_t dik)
	{
		g_menuKey = dik;
		const auto ini = (std::filesystem::current_path() / "Data\\SKSE\\Plugins\\Hearthquill.ini").string();
		WritePrivateProfileStringA("General", "iMenuKey", std::to_string(dik).c_str(), ini.c_str());
		logger::info("menu key now {} (scan code {:#x})", KeyName(dik), dik);
		hub::KeyChanged();
	}

	// a DirectInput scan code's name, as the key reads
	std::string KeyName(std::uint32_t dik)
	{
		if (dik == 0) return "None";
		switch (dik) {
		case 0x01: return "Esc"; case 0x0E: return "Backspace"; case 0x0F: return "Tab"; case 0x1C: return "Enter";
		case 0x1D: return "Left Ctrl"; case 0x9D: return "Right Ctrl"; case 0x2A: return "Left Shift"; case 0x36: return "Right Shift";
		case 0x38: return "Left Alt"; case 0xB8: return "Right Alt"; case 0x39: return "Space"; case 0x3A: return "Caps Lock";
		case 0x29: return "`"; case 0x0C: return "-"; case 0x0D: return "="; case 0x1A: return "["; case 0x1B: return "]";
		case 0x27: return ";"; case 0x28: return "'"; case 0x2B: return "\\"; case 0x33: return ","; case 0x34: return "."; case 0x35: return "/";
		case 0x37: return "Num *"; case 0x4A: return "Num -"; case 0x4E: return "Num +"; case 0x53: return "Num ."; case 0x9C: return "Num Enter"; case 0xB5: return "Num /";
		case 0x45: return "Num Lock"; case 0x46: return "Scroll Lock"; case 0xC5: return "Pause"; case 0xB7: return "Print Screen";
		case 0xC7: return "Home"; case 0xC8: return "Up"; case 0xC9: return "Page Up"; case 0xCB: return "Left"; case 0xCD: return "Right";
		case 0xCF: return "End"; case 0xD0: return "Down"; case 0xD1: return "Page Down"; case 0xD2: return "Insert"; case 0xD3: return "Delete";
		case 0x57: return "F11"; case 0x58: return "F12";
		default: break;
		}
		if (dik >= 0x3B && dik <= 0x44) return "F" + std::to_string(dik - 0x3A);
		if (dik >= 0x02 && dik <= 0x0B) return std::string(1, dik == 0x0B ? '0' : static_cast<char>('1' + dik - 0x02));
		static const char* rows[] = { "QWERTYUIOP", "ASDFGHJKL", "ZXCVBNM" };
		if (dik >= 0x10 && dik <= 0x19) return std::string(1, rows[0][dik - 0x10]);
		if (dik >= 0x1E && dik <= 0x26) return std::string(1, rows[1][dik - 0x1E]);
		if (dik >= 0x2C && dik <= 0x32) return std::string(1, rows[2][dik - 0x2C]);
		static const std::uint32_t num[] = { 0x52, 0x4F, 0x50, 0x51, 0x4B, 0x4C, 0x4D, 0x47, 0x48, 0x49 };
		for (int i = 0; i < 10; ++i) if (dik == num[i]) return "Num " + std::to_string(i);
		char b[16]; std::snprintf(b, sizeof b, "Key %#x", dik); return b;
	}
	const Fonts& GetFonts() { return g_fonts; }
	const RunFonts& GetRunFonts() { return g_run; }
	float UiScale() { return g_ui; }

	ID3D11ShaderResourceView* Texture(const std::string& rel, int* w, int* h)
	{
		auto it = g_tex.find(rel);
		if (it == g_tex.end()) it = g_tex.emplace(rel, LoadPng(Root() / std::filesystem::path(rel))).first;
		if (w) *w = it->second.w;
		if (h) *h = it->second.h;
		return it->second.srv;
	}
}

// The calls the shared scene (src/lab) makes on its mod's overlay
namespace Overlay
{
	void SetOpen(bool a_open) { hq::overlay::SetLab(a_open); }
	void ScreenSize(float& a_w, float& a_h) { hq::overlay::BackSize(a_w, a_h); }
	void OnMenuDisplay() {}   // Hearthquill draws in Present
	int  SehFilter(EXCEPTION_POINTERS* a_info, const char* a_where)
	{
		logger::error("crash caught in {} (code {:#x}): the print run stops", a_where ? a_where : "?", a_info && a_info->ExceptionRecord ? a_info->ExceptionRecord->ExceptionCode : 0);
		return EXCEPTION_EXECUTE_HANDLER;
	}
}
