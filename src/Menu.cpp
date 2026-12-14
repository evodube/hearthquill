// The preview's menu in ImGui. Each action is the preview's function of the same name, ported onto the same `state`
// object (nlohmann::json S); after each one the state goes to the game thread (sync::FromPage), as the page's save() did.
#include "Menu.h"
#include "Audio.h"

#include "Book.h"
#include "BookPool.h"
#include "Editor.h"
#include "Reader.h"
#include "Overlay.h"
#include "Print.h"
#include "Rules.h"
#include "Sync.h"

#define IMGUI_DEFINE_MATH_OPERATORS
#include <imgui.h>
#include <nlohmann/json.hpp>

#include <cfloat>
#include <regex>

namespace hq::menu
{
	using json = nlohmann::json;
	using namespace rules;

	namespace
	{
		// ---------------------------------------------------------------- the preview's constants
		struct Cover { const char* id; const char* name; };
		constexpr std::array<Cover, 9> COVERS{ { { "basicbook01", N_("Knotwork Black") }, { "book02lowpoly02", N_("Gilded Spine") },
			{ "book02lowpoly", N_("Weathered Tome") }, { "basicbook03", N_("Oxblood Corners") }, { "basicbook04", N_("Crimson Ledger") },
			{ "basicbook05", N_("Royal Plum") }, { "basicbook06", N_("Scholar's Crest") }, { "basicbook07", N_("Gilt Frame") },
			{ "book02mg03lowpoly", N_("Arcane Star") } } };
		struct Dye { const char* name; float r, g, b; };
		constexpr std::array<Dye, 6> DYES{ { { N_("Original"), -1, 0, 0 }, { N_("Oxblood"), .30f, .075f, .065f }, { N_("Forest"), .13f, .20f, .12f },
			{ N_("Midnight"), .10f, .13f, .22f }, { N_("Ebony"), .085f, .078f, .072f }, { N_("Saddle"), .40f, .27f, .16f } } };
		constexpr const char* TABS[][2] = { { "desk", N_("Writing desk") }, { "prev", N_("Preview") }, { "bind", N_("Bind cover") }, { "lib", N_("Library") }, { "print", N_("Print") }, { "sound", N_("Settings") } };

		const ImVec4 GOLD{ .847f, .706f, .416f, 1 }, DIM{ .659f, .604f, .51f, 1 }, FINE{ .906f, .78f, .486f, 1 }, SMUDGED{ .788f, .565f, .478f, 1 };

		// ---------------------------------------------------------------- state
		std::mutex  g_bootMtx;
		std::string g_boot;              // the save's state, from the game thread
		json        S;                   // the preview's `state`
		bool        g_have = false;
		std::string g_tab = "desk";
		std::string g_toast;
		double      g_toastAt = -10;
		int         P_book = 0, P_n = 5; // the preview's P
		std::string g_pWarn, g_pressWarn;
		bool        g_close = false;
		std::mutex  g_resMtx;
		std::string g_result;             // the last print run (title line, then the scores)
		editor::Editor g_ed;              // the manuscript on the desk
		reader::View   g_prev, g_read;    // the Preview tab; a bound book opened with Read
		bool           g_reading = false;
		json           g_readBook;

		void Toast(std::string m) { g_toast = std::move(m); g_toastAt = ImGui::GetTime(); }
		// a material by the game's own name for it (so in the game's language), else its English one
		const char* ItemName(const rules::Item& it)
		{
			if (auto* f = RE::TESForm::LookupByID(it.formID); f && f->GetName() && *f->GetName()) return f->GetName();
			return T(it.name);
		}

		void Save()   // the preview's save(): the state goes to the plugin, which applies it to the game
		{
			auto s = S.dump();
			SKSE::GetTaskInterface()->AddTask([s = std::move(s)] { sync::FromPage(s); });
		}

		std::string VisibleFresh(const std::string& t)
		{
			static const std::regex tag(
				R"(<\/?(b|i|u)>|<p\s+align\s*=\s*['"]?(center|left|right)['"]?\s*>|<\/p>|<font\s+size\s*=\s*['"]?(\d+)['"]?\s*>|<\/font>|<br\s*\/?>|\[pagebreak\])",
				std::regex::ECMAScript | std::regex::icase);
			return std::regex_replace(t, tag, "");
		}
		// the text without its markup, remembered per text (the desk's meter, the drafts' excerpts and the bind tab asked
		// for it every frame, a regex over the whole book each time)
		struct VisInfo { std::string vis, excerpt; std::size_t words = 0; };
		const VisInfo& Vis(const std::string& t)
		{
			static std::unordered_map<std::size_t, VisInfo> cache;
			const std::size_t key = std::hash<std::string>{}(t) ^ (t.size() * 0x9E3779B97F4A7C15ull);
			if (auto it = cache.find(key); it != cache.end()) return it->second;
			if (cache.size() > 256) cache.clear();
			VisInfo v; v.vis = VisibleFresh(t);
			bool in = false, sp = false;
			for (char c : v.vis) {
				const bool w = c == ' ' || c == '\n' || c == '\t' || c == '\r';
				if (!w && !in) ++v.words;
				in = !w;
				if (v.excerpt.size() < 140) { if (w) { if (!sp && !v.excerpt.empty()) v.excerpt += ' '; sp = true; } else { v.excerpt += c; sp = false; } }
			}
			while (!v.excerpt.empty() && v.excerpt.back() == ' ') v.excerpt.pop_back();
			return cache.emplace(key, std::move(v)).first->second;
		}
		const std::string& Visible(const std::string& t) { return Vis(t).vis; }
		std::string Num(long long v)   // toLocaleString
		{
			std::string s = std::to_string(v), o;
			for (std::size_t i = 0; i < s.size(); ++i) { o += s[i]; if ((s.size() - i - 1) % 3 == 0 && i + 1 < s.size() && s[i] != '-') o += ','; }
			return o;
		}
		int Level() { return LevelOf(S.value("xp", 0)); }
		Grade GradeFrom(const std::string& g) { return g == "Fine" ? Grade::Fine : g == "Smudged" ? Grade::Smudged : Grade::Good; }
		// a book's effort ({typed, pasted, secs} on its entry; none: from before it was kept) and what it's worth by it
		rules::Effort EffortOf(const json& b)
		{
			const auto it = b.find("eff");
			if (it == b.end() || !it->is_object()) return {};
			return { it->value("typed", 0.0), it->value("pasted", 0.0), it->value("secs", 0.0) };
		}
		double EffChars(const json& b) { return rules::EffortChars(Vis(b.value("text", "")).vis, EffortOf(b)); }
		long long BookValue(const json& b, Grade g) { return rules::BookValue(static_cast<std::size_t>(EffChars(b)), Level(), g); }
		// the desk's effort, a fresh one for a new book; text written before effort was kept is credited as 60% typed
		json FreshEffort(const std::string& text = "")
		{
			const double t = static_cast<double>(Vis(text).vis.size()) * .6;
			return { { "typed", t }, { "pasted", 0.0 }, { "secs", t / 5 } };
		}
		book::Fonts BookFonts() { return { overlay::GetFonts().book, overlay::GetFonts().bookItalic }; }
		int PagesOf(const json& b) { return book::PagesOf(b.value("title", ""), b.value("author", ""), b.value("text", ""), BookFonts()); }
		std::string CoverLabel(const json& b)
		{
			const int d = b.value("dye", 0), c = std::clamp(b.value("cover", 0), 0, 8);
			return std::string(d > 0 && d < 6 ? std::string(T(DYES[d].name)) + " " : "") + T(COVERS[c].name);
		}
		double SaleFactorOf(const std::string& title) { return SaleFactor(S["sold"].value(title, 0), Level()); }

		constexpr std::size_t kMaxTitle = 25;
		// a text box on a std::string; maxChars > 0 holds it to that many characters (letters, not bytes) as it's typed or
		// pasted into - in the box itself, which keeps its own copy while it's being edited
		struct InputCtx { std::string* s; std::size_t maxChars; };
		bool InputStr(const char* id, std::string& s, ImGuiInputTextFlags fl = 0, ImVec2 size = { 0, 0 }, bool multi = false, std::size_t maxChars = 0)
		{
			auto cb = [](ImGuiInputTextCallbackData* d) -> int {
				auto* c = static_cast<InputCtx*>(d->UserData);
				if (d->EventFlag == ImGuiInputTextFlags_CallbackResize) {
					c->s->resize(static_cast<std::size_t>(d->BufTextLen));
					d->Buf = c->s->data();
				} else if (d->EventFlag == ImGuiInputTextFlags_CallbackEdit && c->maxChars) {
					int i = 0; std::size_t n = 0;
					while (i < d->BufTextLen && n < c->maxChars) {
						const unsigned char b = static_cast<unsigned char>(d->Buf[i]);
						i += b >= 0xF0 ? 4 : b >= 0xE0 ? 3 : b >= 0xC0 ? 2 : 1;
						++n;
					}
					if (i < d->BufTextLen) d->DeleteChars(i, d->BufTextLen - i);
				}
				return 0;
			};
			InputCtx ctx{ &s, maxChars };
			fl |= ImGuiInputTextFlags_CallbackResize | (maxChars ? ImGuiInputTextFlags_CallbackEdit : 0);
			return multi ? ImGui::InputTextMultiline(id, s.data(), s.capacity() + 1, size, fl, cb, &ctx)
			             : ImGui::InputText(id, s.data(), s.capacity() + 1, fl, cb, &ctx);
		}

		bool Btn(const char* label, bool primary = false, bool enabled = true, ImVec2 size = { 0, 0 })
		{
			if (!enabled) ImGui::BeginDisabled();
			if (primary) {
				ImGui::PushStyleColor(ImGuiCol_Button, GOLD);
				ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(.92f, .78f, .5f, 1));
				ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(.1f, .07f, .04f, 1));
			}
			std::string up = label;
			for (auto& c : up) if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 32);   // (a-z only: UTF-8 letters left whole)
			const bool r = ImGui::Button(up.c_str(), size);
			if (primary) ImGui::PopStyleColor(3);
			if (!enabled) ImGui::EndDisabled();
			return r && enabled;
		}

		void Heading(const char* t, bool big = false)
		{
			ImGui::PushFont(big ? overlay::GetFonts().headBig : overlay::GetFonts().head);
			ImGui::TextUnformatted(t);
			ImGui::PopFont();
		}

		// ---------------------------------------------------------------- the layout's pieces: every tab is built of these,
		// so the spacing is one spacing everywhere
		constexpr float kPad = 24, kGap = 16, kSection = 26;   // inside a panel; between things side by side; above a section
		ImU32 Col(const ImVec4& c, float a = 1) { return ImGui::GetColorU32(ImVec4(c.x, c.y, c.z, c.w * a)); }
		// a framed panel: its padding, and its text wrapping at its edge (nothing runs off it)
		void Panel(const char* id, ImVec2 size, bool scroll = false)
		{
			ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, { kPad, kPad - 4 });
			ImGui::BeginChild(id, size, true, scroll ? 0 : (ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse));
			ImGui::PopStyleVar();
			ImGui::PushTextWrapPos(0);
		}
		void EndPanel() { ImGui::PopTextWrapPos(); ImGui::EndChild(); }
		// a section's title: Cinzel, a fine rule under it, and room after
		void Section(const char* t, const char* right = nullptr, bool first = false)
		{
			if (!first) ImGui::Dummy({ 0, kSection - ImGui::GetStyle().ItemSpacing.y });
			const float y = ImGui::GetCursorPosY();
			Heading(t);
			if (right) {
				ImGui::SameLine(ImGui::GetContentRegionMax().x - ImGui::CalcTextSize(right).x);
				ImGui::SetCursorPosY(y + 4);
				ImGui::TextColored(DIM, "%s", right);
			}
			const ImVec2 p = ImGui::GetCursorScreenPos();
			ImGui::GetWindowDrawList()->AddLine({ p.x, p.y - 3 }, { p.x + ImGui::GetContentRegionAvail().x, p.y - 3 }, Col(GOLD, .28f));
			ImGui::Dummy({ 0, 6 });
		}
		void Note(const char* t, const ImVec4& c = DIM) { ImGui::PushStyleColor(ImGuiCol_Text, c); ImGui::TextWrapped("%s", t); ImGui::PopStyleColor(); }
		// a label and its value on one line, the values in a column
		void Row(const char* k, const std::string& v, float col = 140)
		{
			ImGui::TextColored(DIM, "%s", k);
			ImGui::SameLine(col);
			ImGui::TextWrapped("%s", v.c_str());
		}
		// a button's width (upper case, as Btn draws it), to lay buttons from the right
		float BtnW(const char* label)
		{
			std::string up = label;
			for (auto& c : up) if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 32);   // (a-z only: UTF-8 letters left whole)
			return ImGui::CalcTextSize(up.c_str()).x + ImGui::GetStyle().FramePadding.x * 2;
		}

		// ---------------------------------------------------------------- the desk (preview: loadDesk / saveDraft / leaveCurrent)
		json* CurDraft()
		{
			for (auto& d : S["drafts"]) if (d.value("id", "") == S.value("cur", json()).get<std::string>()) return &d;
			return nullptr;
		}
		bool IsEmpty() { const auto& v = Visible(S.value("text", "")); return v.find_first_not_of(" \t\r\n") == std::string::npos; }
		bool IsDirty()
		{
			if (IsEmpty()) return false;
			const json* d = S["cur"].is_string() ? CurDraft() : nullptr;
			return !d || d->value("title", "") != S.value("title", "") || d->value("author", "") != S.value("author", "") || d->value("text", "") != S.value("text", "");
		}
		long long NowMs() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count(); }
		bool SaveDraft(bool quiet)
		{
			if (IsEmpty()) return false;
			json* d = S["cur"].is_string() ? CurDraft() : nullptr;
			if (!d) {
				S["drafts"].insert(S["drafts"].begin(), json{ { "id", "d" + std::to_string(NowMs()) } });
				d = &S["drafts"][0];
				S["cur"] = (*d)["id"];
			}
			(*d)["title"] = S.value("title", ""); (*d)["author"] = S.value("author", ""); (*d)["text"] = S.value("text", ""); (*d)["saved"] = NowMs();
			(*d)["eff"] = S["eff"];
			Save();
			if (!quiet) Toast(F("Saved \"%s\" to your drafts", (S.value("title", "").empty() ? std::string(T("Untitled")) : S.value("title", "")).c_str()));
			return true;
		}
		void LoadDesk(const std::string& t, const std::string& a, const std::string& x, const json& id, const json& eff = json())
		{
			S["cur"] = id.is_string() ? id : json(nullptr);
			S["title"] = t; S["author"] = a; S["text"] = x;
			S["eff"] = eff.is_object() ? eff : FreshEffort(x);
		}
		void LeaveCurrent() { if (IsDirty() && SaveDraft(true)) Toast(F("Saved \"%s\" to your drafts", (S.value("title", "").empty() ? std::string(T("Untitled")) : S.value("title", "")).c_str())); }

		editor::Fonts EdFonts() { const auto& F = overlay::GetFonts(); return { F.book, F.bookItalic, F.ui }; }

		void TabDesk()
		{
			std::string title = S.value("title", ""), author = S.value("author", "");
			Panel("desk", { 0, 0 });
			// the title and author, and the meter at the right: characters of the 40,000 a book can hold, and words
			ImGui::AlignTextToFramePadding(); ImGui::TextColored(DIM, T("Title")); ImGui::SameLine();
			ImGui::SetNextItemWidth(380);
			if (InputStr("##title", title, 0, { 0, 0 }, false, kMaxTitle)) S["title"] = title;   // (at most 25 characters)
			ImGui::SameLine(0, 28);
			ImGui::AlignTextToFramePadding(); ImGui::TextColored(DIM, T("Author")); ImGui::SameLine();
			ImGui::SetNextItemWidth(260); if (InputStr("##author", author)) S["author"] = author;
			{
				const auto& vi = Vis(S.value("text", ""));
				char meter[96];
				std::snprintf(meter, sizeof meter, T("%s / %s characters  \xC2\xB7  %s words"), Num(static_cast<long long>(vi.vis.size())).c_str(), Num(kMaxChars).c_str(), Num(static_cast<long long>(vi.words)).c_str());
				ImGui::SameLine(ImGui::GetContentRegionMax().x - ImGui::CalcTextSize(meter).x);
				ImGui::AlignTextToFramePadding();
				ImGui::TextColored(vi.vis.size() >= kMaxChars ? SMUDGED : DIM, "%s", meter);
			}
			ImGui::Dummy({ 0, 4 });
			// the manuscript: a page of a readable width, in the middle
			const float avail = ImGui::GetContentRegionAvail().x, pw = std::min(avail, 1040.f);
			const float edH = ImGui::GetContentRegionAvail().y - ImGui::GetFrameHeight() - 18;
			ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (avail - pw) / 2);
			ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, { 0, 0 });
			ImGui::BeginChild("page", { pw, edH }, false, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
			ImGui::PopStyleVar();
			g_ed.Load(S.value("text", ""));
			if (g_ed.Draw("manuscript", edH, EdFonts(), kMaxChars)) S["text"] = g_ed.Text();
			ImGui::EndChild();
			// the book's effort: what was typed and pasted, and the time spent writing (while keys were going)
			if (!S["eff"].is_object()) S["eff"] = FreshEffort(S.value("text", ""));
			if (g_ed.typed > 0 || g_ed.pasted > 0) {
				S["eff"]["typed"] = S["eff"].value("typed", 0.0) + g_ed.typed;
				S["eff"]["pasted"] = S["eff"].value("pasted", 0.0) + g_ed.pasted;
				g_ed.typed = g_ed.pasted = 0;
			}
			if (g_ed.lastKey >= 0 && ImGui::GetTime() - g_ed.lastKey < 5) S["eff"]["secs"] = S["eff"].value("secs", 0.0) + ImGui::GetIO().DeltaTime;
			if (g_ed.saveRequested) { g_ed.saveRequested = false; if (!SaveDraft(false)) Toast(T("Nothing to save yet.")); }
			// the actions: keeping it at the left, going on with it at the right
			ImGui::Dummy({ 0, 4 });
			if (Btn(T("Save book"))) { if (!SaveDraft(false)) Toast(T("Nothing to save yet.")); }
			ImGui::SameLine();
			if (Btn(T("New book"))) { LeaveCurrent(); LoadDesk("", S.value("author", "Dragonborn"), "", json(nullptr)); Save(); }
			const float sp = ImGui::GetStyle().ItemSpacing.x;
			ImGui::SameLine(ImGui::GetContentRegionMax().x - BtnW(T("Preview")) - sp - BtnW(T("Bind cover")));
			if (Btn(T("Preview"))) g_tab = "prev";
			ImGui::SameLine();
			if (Btn(T("Bind cover"), true)) g_tab = "bind";
			EndPanel();
		}

		// the preview's Preview tab: the desk's book as it reads in game
		void TabPreview()
		{
			const std::string t = S.value("title", ""), a = S.value("author", "");
			reader::Set(g_prev, t.empty() ? T("Untitled") : t, a.empty() ? T("Anonymous") : a, S.value("text", ""), BookFonts());
			Panel("prev", { 0, 0 });
			{   // the spread and its pager, in the middle of the panel
				const float w = ImGui::GetContentRegionAvail().x, sc = std::min(1.25f, (w - 8) / (book::kPageW * 2));
				const float h = book::kPageH * sc + 16 + ImGui::GetFrameHeight();
				ImGui::SetCursorPosY(ImGui::GetCursorPosY() + std::max(6.f, (ImGui::GetContentRegionAvail().y - h) / 2));
			}
			reader::Draw(g_prev, ImGui::GetContentRegionAvail().x, BookFonts(), !g_reading);
			EndPanel();
		}

		// Read: a bound book in the reader, over the menu (openBook)
		void DrawReader()
		{
			if (!g_reading) return;
			const auto& io = ImGui::GetIO();
			ImGui::GetForegroundDrawList();
			ImGui::SetNextWindowPos({ 0, 0 });
			ImGui::SetNextWindowSize(io.DisplaySize);
			ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(.04f, .03f, .02f, .92f));
			ImGui::Begin("##reader", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
			ImGui::SetCursorPos({ io.DisplaySize.x - 150, 24 });
			if (Btn(T("Close"))) g_reading = false;
			const float w = std::min(io.DisplaySize.x - 80, 1100.f);
			ImGui::SetCursorPos({ (io.DisplaySize.x - w) / 2, std::max(70.f, (io.DisplaySize.y - book::kPageH * 1.25f - 80) / 2) });
			ImGui::BeginGroup();
			reader::Draw(g_read, w, BookFonts(), true);
			ImGui::EndGroup();
			ImGui::End();
			ImGui::PopStyleColor();
		}

		// ---------------------------------------------------------------- bind (preview: fillBind / pick / #bindBtn)
		void CoverImage(int k, int d, ImVec2 size, bool big)
		{
			const std::string p = std::string("Covers/") + (big ? "big/" : "") + "c" + std::to_string(k) + "_d" + std::to_string(d) + ".png";
			if (auto* srv = overlay::Texture(p)) ImGui::Image(reinterpret_cast<ImTextureID>(srv), size);
			else ImGui::Dummy(size);
		}

		void TabBind()
		{
			int cover = std::clamp(S.value("cover", 0), 0, 8), dye = std::clamp(S.value("dye", 0), 0, 5);
			auto pick = [&] { S["cover"] = cover; S["dye"] = dye; Save(); };
			const float L = std::min(600.f, ImGui::GetContentRegionAvail().x * .42f);
			Panel("bindL", { L, 0 });
			const float inner = ImGui::GetContentRegionAvail().x;
			// the cover, large, in the middle; under it its name between the arrows, then its colours, then all nine
			const float ih = std::min(ImGui::GetContentRegionAvail().y - 230, inner * 1.1f);
			ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (inner - ih * .8f) / 2);
			CoverImage(cover, dye, { ih * .8f, ih }, true);
			ImGui::Dummy({ 0, 4 });
			const float fh = ImGui::GetFrameHeight();
			if (ImGui::Button("<", { fh, fh })) { cover = (cover + 8) % 9; pick(); }
			{
				ImGui::SameLine();
				ImGui::PushFont(overlay::GetFonts().head);
				const float nw = ImGui::CalcTextSize(T(COVERS[cover].name)).x;
				ImGui::SetCursorPosX(ImGui::GetCursorStartPos().x + (inner - nw) / 2);
				ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted(T(COVERS[cover].name));
				ImGui::PopFont();
			}
			ImGui::SameLine(ImGui::GetContentRegionMax().x - fh);
			if (ImGui::Button(">", { fh, fh })) { cover = (cover + 1) % 9; pick(); }
			{
				char sub[64]; std::snprintf(sub, sizeof sub, T("Cover %d of 9  \xC2\xB7  %s"), cover + 1, T(DYES[dye].name));
				ImGui::SetCursorPosX(ImGui::GetCursorStartPos().x + (inner - ImGui::CalcTextSize(sub).x) / 2);
				ImGui::TextColored(DIM, "%s", sub);
			}
			ImGui::Dummy({ 0, 6 });
			{   // the colours, centred
				constexpr float sw = 30, gap = 12;
				ImGui::SetCursorPosX(ImGui::GetCursorStartPos().x + (inner - (6 * sw + 5 * gap)) / 2);
				for (int k = 0; k < 6; ++k) {
					if (k) ImGui::SameLine(0, gap);
					const auto& D = DYES[k];
					const ImVec4 c = D.r < 0 ? ImVec4(.42f, .29f, .16f, 1) : ImVec4(std::min(1.f, D.r * 1.6f), std::min(1.f, D.g * 1.6f), std::min(1.f, D.b * 1.6f), 1);
					ImGui::PushID(k);
					if (ImGui::ColorButton(T(D.name), c, ImGuiColorEditFlags_NoBorder, { sw, sw })) { dye = k; pick(); }
					if (k == dye) ImGui::GetWindowDrawList()->AddRect(ImGui::GetItemRectMin() - ImVec2(4, 4), ImGui::GetItemRectMax() + ImVec2(4, 4), Col(GOLD), 0, 0, 2);
					ImGui::PopID();
				}
			}
			ImGui::Dummy({ 0, 8 });
			{   // the nine covers, spread across
				const float tw = 44, th = 55, gap = std::max(6.f, (inner - 9 * tw) / 8);
				for (int k = 0; k < 9; ++k) {
					if (k) ImGui::SameLine(0, gap);
					ImGui::PushID(100 + k);
					const ImVec2 p = ImGui::GetCursorScreenPos();
					if (ImGui::InvisibleButton("c", { tw, th })) { cover = k; pick(); }
					if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T(COVERS[k].name));
					ImGui::SetCursorScreenPos(p);
					CoverImage(k, dye, { tw, th }, false);
					if (k == cover) ImGui::GetWindowDrawList()->AddRect(p - ImVec2(3, 3), p + ImVec2(tw + 3, th + 3), Col(GOLD), 0, 0, 2);
					ImGui::PopID();
				}
			}
			EndPanel();
			ImGui::SameLine(0, kGap);
			Panel("bindR", { 0, 0 });
			Section(T("Bind your book"), nullptr, true);
			const std::string title = S.value("title", ""), author = S.value("author", ""), text = S.value("text", "");
			const json        cur{ { "title", title }, { "author", author }, { "text", text } };
			Row(T("Title"), title.empty() ? T("Untitled") : title);
			Row(T("Author"), author.empty() ? T("Anonymous") : author);
			Row(T("Length"), F("%s characters, %d pages", Num(static_cast<long long>(Vis(text).vis.size())).c_str(), PagesOf(cur)));
			{
				const double c = rules::Craft(Vis(text).vis);
				json eff = S["eff"].is_object() ? S["eff"] : FreshEffort(text);
				const json probe{ { "text", text }, { "eff", eff } };
				Row(T("Craft"), F("%s: %s of its characters count toward its worth and its readers", T(rules::CraftName(c)), Num(rules::JsRound(EffChars(probe))).c_str()));
			}
			Row(T("Cover"), std::string(T(COVERS[cover].name)) + ", " + T(DYES[dye].name));
			Row(T("Game mesh"), pool::CoverModel(static_cast<std::uint8_t>(cover), static_cast<std::uint8_t>(dye)));
			ImGui::Dummy({ 0, 6 });
			Note(T("Once it's bound, the cover is locked, so every copy you print looks the same. There are 9 vanilla covers, each in its own colour or one of 5 recolours."));
			ImGui::Dummy({ 0, 6 });
			const bool full = S["lib"].size() >= static_cast<std::size_t>(kPoolSize), empty = IsEmpty();
			if (Btn(T("Bind book"), true, !full && !empty)) {
				S["lib"].push_back({ { "title", title.empty() ? "Untitled" : title }, { "author", author.empty() ? "Anonymous" : author },
					{ "cover", cover }, { "dye", dye }, { "text", text }, { "eff", S["eff"].is_object() ? S["eff"] : FreshEffort(text) } });
				Toast(F("Bound \"%s\" in %s: slot %d of %d", (title.empty() ? std::string(T("Untitled")) : title).c_str(),
					((dye ? std::string(T(DYES[dye].name)) + " " : std::string()) + T(COVERS[cover].name)).c_str(), static_cast<int>(S["lib"].size()), kPoolSize));
				const json cid = S["cur"];
				json keep = json::array();
				for (auto& d : S["drafts"]) if (d.value("id", "") != (cid.is_string() ? cid.get<std::string>() : "")) keep.push_back(d);
				S["drafts"] = keep;   // it's a finished book now
				LoadDesk("", author.empty() ? "Dragonborn" : author, "", json(nullptr));
				Save();
				g_tab = "lib";
			}
			ImGui::SameLine();
			if (Btn(T("Back to writing"))) g_tab = "desk";
			if (full) Note(T("All 250 book slots are used."), SMUDGED);
			else if (empty) Note(T("Write something first."), SMUDGED);
			EndPanel();
		}

		// ---------------------------------------------------------------- library (preview: renderLib / renderDrafts / renderStock / sell)

		void TabSound()
		{
			Panel("sound", { 0, 0 });
			Section(T("Hotkey"), nullptr, true);
			Note(T("The key that opens and closes this menu."));
			ImGui::Dummy({ 0, 6 });
			{
				ImGui::AlignTextToFramePadding();
				ImGui::PushFont(overlay::GetFonts().head); ImGui::TextUnformatted(T("Menu key")); ImGui::PopFont();
				ImGui::SameLine(470);
				const bool binding = overlay::IsBinding();
				ImGui::AlignTextToFramePadding();
				if (binding) ImGui::TextColored(GOLD, T("Press a key...  (Esc cancels)"));
				else ImGui::Text("%s", T(overlay::KeyName(overlay::GetMenuKey()).c_str()));
				ImGui::SameLine(470 + 260);
				if (binding) { if (Btn(T("Cancel"))) overlay::CancelBind(); }
				else if (Btn(T("Change"))) overlay::StartBind();
				ImGui::SameLine();
				if (Btn(T("Reset"), false, !binding && overlay::GetMenuKey() != 0x40)) overlay::SaveMenuKey(0x40);
				ImGui::SameLine();
				if (Btn(T("Unbind"), false, !binding && overlay::GetMenuKey() != 0)) overlay::SaveMenuKey(0);
			}
			ImGui::Dummy({ 0, 18 });
			Section(T("Sound"), nullptr, true);
			Note(T("How loud Hearthquill's own sounds are. The game's volume settings don't touch these."));
			ImGui::Dummy({ 0, 10 });
			static const char* kName[] = { N_("Master"), N_("Printing press"), N_("Binding bench"), N_("Shop and reader") };
			static const char* kWhat[] = { N_("Everything below"),
				N_("The press's creaks and thud, the carriage, the paper, the ink roller"),
				N_("The awl, needle and thread, the shears, the paste brush, the leather"),
				N_("Coins when buying and selling, opening a book, turning its pages") };
			static const char* kTest[] = { "press_", "press_", "snip_", "" };
			const float textW = 470;
			for (int g = 0; g < 4; ++g) {
				ImGui::PushID(g);
				// its name and what it covers at the left; its slider, Test and Reset beside them
				const float y = ImGui::GetCursorPosY();
				ImGui::BeginGroup();
				ImGui::PushFont(overlay::GetFonts().head); ImGui::TextUnformatted(T(kName[g])); ImGui::PopFont();
				ImGui::TextColored(DIM, "%s", T(kWhat[g]));
				ImGui::EndGroup();
				const float h = ImGui::GetItemRectSize().y;
				ImGui::SameLine(textW);
				ImGui::SetCursorPosY(y + (h - ImGui::GetFrameHeight()) / 2);
				int v = static_cast<int>(std::lround(Audio::GetVolume(g) * 100));
				ImGui::SetNextItemWidth(360);
				if (ImGui::SliderInt("##v", &v, 0, 100, "%d%%")) Audio::SetVolume(g, v / 100.f, false);
				if (ImGui::IsItemDeactivatedAfterEdit()) { Audio::SetVolume(g, v / 100.f, true); if (g == 3) Audio::Gold(true); else Audio::Take(kTest[g], .8f, .04f); }
				ImGui::SameLine();
				if (Btn(T("Test"))) { if (g == 3) Audio::Gold(true); else Audio::Take(kTest[g], .8f, .04f); }
				ImGui::SameLine();
				const int def = static_cast<int>(std::lround(Audio::DefaultVolume(g) * 100));
				if (Btn(T("Reset"), false, v != def)) { Audio::SetVolume(g, Audio::DefaultVolume(g), true); }
				ImGui::SetCursorPosY(y + h);
				if (g < 3) {
					ImGui::Dummy({ 0, 4 });
					const ImVec2 p = ImGui::GetCursorScreenPos();
					ImGui::GetWindowDrawList()->AddLine(p, { p.x + textW + 360 + BtnW(T("Test")) + BtnW(T("Reset")) + 20, p.y }, Col(ImGui::GetStyleColorVec4(ImGuiCol_Border), .5f));
					ImGui::Dummy({ 0, 8 });
				}
				ImGui::PopID();
			}
			EndPanel();
		}

		// cards in a grid: as many as fit at least minW wide, sharing the width evenly
		struct Grid { int n; float w; };
		Grid GridFor(float minW)
		{
			const float avail = ImGui::GetContentRegionAvail().x;
			const int   n = std::max(1, static_cast<int>((avail + kGap) / (minW + kGap)));
			return { n, (avail - (n - 1) * kGap) / n };
		}
		// a card: a framed box of its own, its buttons along its foot
		void Card(const char* id, ImVec2 size)
		{
			ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, { 18, 16 });
			ImGui::BeginChild(id, size, true, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
			ImGui::PopStyleVar();
			ImGui::PushTextWrapPos(0);
		}
		void CardFoot() { ImGui::SetCursorPosY(ImGui::GetWindowHeight() - ImGui::GetFrameHeight() - 16); }
		void EndCard() { ImGui::PopTextWrapPos(); ImGui::EndChild(); }
		// one line of text, cut with an ellipsis to fit
		void Clipped(const std::string& t, const ImVec4& c)
		{
			const float w = ImGui::GetContentRegionAvail().x;
			std::string s = t;
			if (ImGui::CalcTextSize(s.c_str()).x > w) {
				while (!s.empty() && ImGui::CalcTextSize((s + "...").c_str()).x > w) s.pop_back();
				while (!s.empty() && s.back() == ' ') s.pop_back();
				s += "...";
			}
			ImGui::TextColored(c, "%s", s.c_str());
		}

		void TabLib()
		{
			Panel("lib", { 0, 0 }, true);
			{
				char slots[48]; std::snprintf(slots, sizeof slots, T("Book slots  %d / %d"), static_cast<int>(S["lib"].size()), kPoolSize);
				Section(T("Drafts"), slots, true);
			}
			Note(T("Saved books you're still writing. Drafts don't use a book slot until you bind them."));
			ImGui::Dummy({ 0, 4 });
			if (S["drafts"].empty()) Note(T("No saved drafts. Use Save book on the writing desk."));
			int del = -1;
			{
				const Grid gr = GridFor(300);
				for (std::size_t k = 0; k < S["drafts"].size(); ++k) {
					const auto d = S["drafts"][k];
					if (k % gr.n) ImGui::SameLine(0, kGap);
					ImGui::PushID(static_cast<int>(k));
					Card("d", { gr.w, 176 });
					ImGui::PushFont(overlay::GetFonts().head);
					Clipped(d.value("title", "").empty() ? T("Untitled") : d.value("title", ""), ImGui::GetStyleColorVec4(ImGuiCol_Text));
					ImGui::PopFont();
					const std::string ex = Vis(d.value("text", "")).excerpt;
					Clipped(ex.empty() ? T("(no text yet)") : ex, DIM);
					const bool open = S["cur"].is_string() && d.value("id", "") == S["cur"].get<std::string>();
					ImGui::Text(T("%s characters"), Num(static_cast<long long>(Vis(d.value("text", "")).vis.size())).c_str());
					if (open) { ImGui::SameLine(); ImGui::TextColored(GOLD, T("\xC2\xB7 on the desk")); }
					CardFoot();
					if (Btn(T("Open"))) {
						if (!open) { LeaveCurrent(); LoadDesk(d.value("title", ""), d.value("author", ""), d.value("text", ""), d["id"], d.value("eff", json())); Save(); }
						g_tab = "desk";
					}
					ImGui::SameLine();
					static int s_arm = -1; static double s_armAt = 0;
					const bool armed = s_arm == static_cast<int>(k) && ImGui::GetTime() - s_armAt < 3;
					if (Btn(armed ? T("Delete? Yes") : T("Delete"))) { if (!armed) { s_arm = static_cast<int>(k); s_armAt = ImGui::GetTime(); } else { del = static_cast<int>(k); s_arm = -1; } }
					EndCard();
					ImGui::PopID();
				}
			}
			if (del >= 0) {
				const auto d = S["drafts"][del];
				S["drafts"].erase(static_cast<std::size_t>(del));
				if (S["cur"].is_string() && S["cur"].get<std::string>() == d.value("id", "")) S["cur"] = nullptr;
				Save();
				Toast(F("Deleted the draft \"%s\"", (d.value("title", "").empty() ? std::string(T("Untitled")) : d.value("title", "")).c_str()));
			}
			Section(T("Bound books"));
			if (S["lib"].empty()) Note(T("No bound books yet. Write one on the desk, then bind its cover."));
			int delBook = -1;
			{
				const Grid gr = GridFor(250);
				for (std::size_t k = 0; k < S["lib"].size(); ++k) {
					const auto& b = S["lib"][k];
					if (k % gr.n) ImGui::SameLine(0, kGap);
					ImGui::PushID(1000 + static_cast<int>(k));
					Card("b", { gr.w, 432 });
					{   // the cover, in the middle
						const float cw = 112;
						ImGui::SetCursorPosX((ImGui::GetWindowWidth() - cw) / 2);
						CoverImage(std::clamp(b.value("cover", 0), 0, 8), std::clamp(b.value("dye", 0), 0, 5), { cw, 140 }, false);
					}
					ImGui::Dummy({ 0, 2 });
					ImGui::PushFont(overlay::GetFonts().head);
					Clipped(b.value("title", ""), ImGui::GetStyleColorVec4(ImGuiCol_Text));
					ImGui::PopFont();
					Clipped("by " + b.value("author", "") + "  \xC2\xB7  " + CoverLabel(b), DIM);
					Clipped(Num(static_cast<long long>(Vis(b.value("text", "")).vis.size())) + " characters", DIM);
					ImGui::Dummy({ 0, 2 });
					ImGui::Text(T("Worth %sg a copy"), Num(BookValue(b, Grade::Good)).c_str());
					{
						const double c = rules::Craft(Vis(b.value("text", "")).vis);
						ImGui::TextColored(c >= .5 ? DIM : SMUDGED, T("Craft: %s"), T(rules::CraftName(c)));
						if (ImGui::IsItemHovered()) ImGui::SetTooltip(T("What a book is worth, and the reputation its readers bring, comes from the writing in it:\nwhat you typed (pasted text counts half), the time spent, and whether it reads as real writing."));
						const double got = S["titleRep"].is_object() ? S["titleRep"].value(b.value("title", ""), 0.0) : 0.0;
						// its reputation so far, of the most one title can bring, as a bar
						ImGui::TextColored(got >= kTitleRep ? GOLD : DIM, T("Reputation %d / %d"), static_cast<int>(got), static_cast<int>(kTitleRep));
						const ImVec2 p = ImGui::GetCursorScreenPos(); const float bw = ImGui::GetContentRegionAvail().x;
						ImGui::GetWindowDrawList()->AddRectFilled(p, { p.x + bw, p.y + 4 }, Col(GOLD, .14f));
						ImGui::GetWindowDrawList()->AddRectFilled(p, { p.x + bw * static_cast<float>(std::min(1.0, got / kTitleRep)), p.y + 4 }, Col(GOLD));
						ImGui::Dummy({ 0, 4 });
					}
					CardFoot();
					if (Btn(T("Read"))) { reader::Set(g_read, b.value("title", ""), b.value("author", ""), b.value("text", ""), BookFonts()); g_read.i = 0; g_reading = true; Audio::Play({ "bookopen_0", .55f, 1.f }); }
					ImGui::SameLine();
					if (Btn(T("Print"))) { P_book = static_cast<int>(k); g_tab = "print"; }
					{
						static int s_arm = -1; static double s_armAt = 0;
						const bool  armed = s_arm == static_cast<int>(k) && ImGui::GetTime() - s_armAt < 3;
						const char* dl = armed ? T("Delete? Yes") : T("Delete");
						ImGui::SameLine(ImGui::GetContentRegionMax().x - BtnW(dl));
						if (Btn(dl)) { if (!armed) { s_arm = static_cast<int>(k); s_armAt = ImGui::GetTime(); } else { delBook = static_cast<int>(k); s_arm = -1; } }
						if (ImGui::IsItemHovered()) ImGui::SetTooltip(T("Delete this book: its copies in your pack go too"));
					}
					EndCard();
					ImGui::PopID();
				}
			}
			if (delBook >= 0) {   // the book, its stock, its copies in the player's pack (Sync), its slot retired
				const std::string t = S["lib"][delBook].value("title", "");
				S["lib"].erase(static_cast<std::size_t>(delBook));
				json stock = json::array();
				for (auto& s2 : S["stock"]) {
					const int b = s2.value("book", 0);
					if (b == delBook) continue;
					auto c = s2; if (b > delBook) c["book"] = b - 1; stock.push_back(c);
				}
				S["stock"] = stock;
				if (!S["libDeleted"].is_array()) S["libDeleted"] = json::array();
				S["libDeleted"].push_back(delBook);
				if (P_book == delBook) P_book = 0; else if (P_book > delBook) --P_book;
				Save();
				S.erase("libDeleted");
				Toast(F("Deleted \"%s\"", t.c_str()));
			}
			if (S.value("press", false)) {
				Section(T("Printed copies in your pack"));
				Note(T("Sell them to any merchant who buys books: general goods traders, court wizards, the College's librarian, Khajiit caravans. A day after you sell them, townsfolk have bought and read them: that's where reputation comes from, more for well-written books and Fine copies, little for Smudged ones, and at most 25 from any one title. Each title sells at full price for the first few copies a week, then for less, so writing new books pays better than flooding one."));
				{
					int waiting = 0;
					if (S["readers"].is_array()) for (auto& r : S["readers"]) waiting += r.value("n", 0);
					if (waiting > 0) { ImGui::Dummy({ 0, 2 }); ImGui::TextColored(GOLD, T("On merchants' shelves: %d %s, waiting for readers"), waiting, waiting == 1 ? T("copy") : T("copies")); }
				}
				ImGui::Dummy({ 0, 6 });
				if (S["stock"].empty()) Note(T("None in your pack."));
				else if (ImGui::BeginTable("stock", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_PadOuterX)) {
					ImGui::TableSetupColumn(T("Book"), ImGuiTableColumnFlags_WidthStretch);
					ImGui::TableSetupColumn(T("Grade"), ImGuiTableColumnFlags_WidthFixed, 120);
					ImGui::TableSetupColumn(T("Worth a copy"), ImGuiTableColumnFlags_WidthFixed, 260);
					ImGui::TableSetupColumn(T("In your pack"), ImGuiTableColumnFlags_WidthFixed, 120);
					ImGui::TableHeadersRow();
					for (std::size_t i = 0; i < S["stock"].size(); ++i) {
						const auto s2 = S["stock"][i];
						const auto bi = static_cast<std::size_t>(s2.value("book", 0));
						if (bi >= S["lib"].size()) continue;
						const auto& b = S["lib"][bi];
						const std::string g = s2.value("grade", "Good");
						const double f = SaleFactorOf(b.value("title", ""));
						const long long v = BookValue(b, GradeFrom(g));
						ImGui::TableNextRow(0, ImGui::GetFrameHeight() + 6);
						ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted(b.value("title", "").c_str());
						ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding(); ImGui::TextColored(g == "Fine" ? FINE : g == "Smudged" ? SMUDGED : ImGui::GetStyleColorVec4(ImGuiCol_Text), "%s", T(g.c_str()));
						ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding(); ImGui::Text("%sg", Num(JsRound(static_cast<double>(v) * f)).c_str());
						if (f < 1) { ImGui::SameLine(); ImGui::TextColored(DIM, T("(market %d%%)"), static_cast<int>(JsRound(f * 100))); }
						ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding(); ImGui::Text("%d", s2.value("n", 0));
					}
					ImGui::EndTable();
				}
			}
			ImGui::Dummy({ 0, 8 });
			EndPanel();
		}

		// ---------------------------------------------------------------- print (preview: renderPrint / renderRun / #buyPress)
		void TabPrint()
		{
			if (!S.value("press", false)) {
				Panel("locked", { std::min(680.f, ImGui::GetContentRegionAvail().x), 250 });
				Section(T("No press yet"), nullptr, true);
				Note(T("Printing copies takes a printing press. Buy one and print from here, any time the menu is open."), ImGui::GetStyleColorVec4(ImGuiCol_Text));
				ImGui::Dummy({ 0, 8 });
				if (Btn(T("Buy a printing press, 1,000g"), true)) {
					if (S.value("gold", 0) < kPressCost) g_pressWarn = T("You need 1,000 gold.");
					else { S["gold"] = S.value("gold", 0) - kPressCost; S["press"] = true; Save(); Toast(T("You bought a printing press")); g_pressWarn.clear(); Audio::Gold(false); }
				}
				if (!g_pressWarn.empty()) Note(g_pressWarn.c_str(), SMUDGED);
				EndPanel();
				return;
			}
			if (S["lib"].empty()) {
				Panel("none", { 0, 0 });
				Section(T("Print run"), nullptr, true);
				Note(T("Bind a book first: only bound books can be printed."));
				EndPanel();
				return;
			}
			if (P_book >= static_cast<int>(S["lib"].size())) P_book = 0;
			const auto& b = S["lib"][P_book];
			Panel("run", { std::min(640.f, ImGui::GetContentRegionAvail().x * .48f), 0 });
			Section(T("Print run"), nullptr, true);
			// the book, and how many
			ImGui::TextColored(DIM, T("Book"));
			ImGui::SetNextItemWidth(-1);
			if (ImGui::BeginCombo("##book", b.value("title", "").c_str())) {
				for (std::size_t k = 0; k < S["lib"].size(); ++k)
					if (ImGui::Selectable(S["lib"][k].value("title", "").c_str(), static_cast<int>(k) == P_book)) P_book = static_cast<int>(k);
				ImGui::EndCombo();
			}
			const int pages = PagesOf(b);
			ImGui::TextColored(DIM, T("%s characters  \xC2\xB7  %d pages  \xC2\xB7  %s"), Num(static_cast<long long>(Vis(b.value("text", "")).vis.size())).c_str(), pages, CoverLabel(b).c_str());
			ImGui::Dummy({ 0, 6 });
			{
				const float fh = ImGui::GetFrameHeight();
				ImGui::AlignTextToFramePadding(); ImGui::TextColored(DIM, T("Copies")); ImGui::SameLine(0, 18);
				if (ImGui::Button("-", { fh, fh })) P_n = std::max(1, P_n - 1);
				ImGui::SameLine(0, 0);
				{   // the number, in a box between its buttons
					const ImVec2 p = ImGui::GetCursorScreenPos();
					ImGui::Dummy({ 56, fh });
					ImGui::GetWindowDrawList()->AddRect(p, p + ImVec2(56, fh), ImGui::GetColorU32(ImGuiCol_Border));
					const std::string n = std::to_string(P_n);
					const ImVec2 ts = ImGui::CalcTextSize(n.c_str());
					ImGui::GetWindowDrawList()->AddText(p + ImVec2((56 - ts.x) / 2, (fh - ts.y) / 2), ImGui::GetColorU32(ImGuiCol_Text), n.c_str());
				}
				ImGui::SameLine(0, 0);
				if (ImGui::Button("+", { fh, fh })) P_n = std::min(20, P_n + 1);
				ImGui::SameLine(0, 14); ImGui::AlignTextToFramePadding(); ImGui::TextColored(DIM, T("one sheet and one of each material a copy"));
			}
			ImGui::Dummy({ 0, 6 });
			const Needs nd = NeedsFor(pages, P_n);
			const int   need[5] = { nd.paper, nd.ink, nd.charcoal, nd.strips, nd.leather };
			bool ok = true;
			if (ImGui::BeginTable("mats", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_PadOuterX)) {
				ImGui::TableSetupColumn(T("Material"), ImGuiTableColumnFlags_WidthStretch);
				ImGui::TableSetupColumn(T("Need"), ImGuiTableColumnFlags_WidthFixed, 56);
				ImGui::TableSetupColumn(T("Have"), ImGuiTableColumnFlags_WidthFixed, 56);
				ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, 130);
				ImGui::TableHeadersRow();
				for (int i = 0; i < 5; ++i) {
					const auto& it = kItems[i];
					const int have = S["inv"].value(it.key, 0);
					const bool shortOf = have < need[i];
					ok = ok && !shortOf;
					ImGui::TableNextRow(0, ImGui::GetFrameHeight() + 6);   // (every row one height, a Buy button in it or not)
					ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding(); ImGui::Text("%s", ItemName(it));
					ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding(); ImGui::Text("%d", need[i]);
					ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding(); ImGui::TextColored(shortOf ? SMUDGED : ImGui::GetStyleColorVec4(ImGuiCol_Text), "%d", have);
					ImGui::TableNextColumn();
					if (shortOf) {
						const int miss = need[i] - have;
						ImGui::PushID(i);
						if (Btn(F("Buy %d (%dg)", miss, miss * it.value).c_str(), false, true, { -1, 0 })) {
							if (S.value("gold", 0) < miss * it.value) g_pWarn = T("Not enough gold.");
							else { S["gold"] = S.value("gold", 0) - miss * it.value; S["inv"][it.key] = have + miss; Save(); Audio::Gold(false); }
						}
						ImGui::PopID();
					}
				}
				ImGui::EndTable();
			}
			double per = 0;
			for (int i = 0; i < 5; ++i) per += need[i] * kItems[i].value;
			per /= P_n;
			const long long good = BookValue(b, Grade::Good);
			// what a copy is worth by its grade, three across
			ImGui::Dummy({ 0, 10 });
			{
				const float cw = ImGui::GetContentRegionAvail().x / 3;
				int k = 0;
				for (auto [g, name, col] : { std::tuple{ Grade::Fine, T("Fine  +10%"), FINE }, std::tuple{ Grade::Good, T("Good"), ImGui::GetStyleColorVec4(ImGuiCol_Text) }, std::tuple{ Grade::Smudged, T("Smudged  -15%"), SMUDGED } }) {
					if (k) ImGui::SameLine(ImGui::GetCursorStartPos().x + cw * k);
					ImGui::BeginGroup();
					ImGui::PushFont(overlay::GetFonts().uiBig); ImGui::Text(T("%s gold"), Num(BookValue(b, g)).c_str()); ImGui::PopFont();
					ImGui::TextColored(col, "%s", name);
					ImGui::EndGroup();
					++k;
				}
			}
			char note[160];
			std::snprintf(note, sizeof note, T("A copy's worth by its grade. Materials come to about %.0fg a copy (%d%% of a Good copy)."), per, static_cast<int>(JsRound(per / std::max<long long>(1, good) * 100)));
			Note(note);
			ImGui::Dummy({ 0, 8 });
			const bool longEnough = Vis(b.value("text", "")).vis.size() >= kMinChars;
			if (Btn(T("Start printing"), true, ok && longEnough)) {
				// the run at the press, in its own scene (Print.cpp); the menu comes back with its result
				g_close = true;
				{ std::lock_guard lk(g_resMtx); g_result.clear(); }
				Save(); g_have = false;   // the state is the run's now; the menu reloads it when the run is over
				SKSE::GetTaskInterface()->AddTask([book = P_book, n = P_n, pages] { print::Start(book, n, pages); });
			}
			const std::string warn = !longEnough ? F("A book needs at least %d characters before it's worth printing.", static_cast<int>(kMinChars))
			                         : ok ? g_pWarn : T("You need more materials. Buy what's missing above (at vanilla item value).");
			if (!warn.empty()) Note(warn.c_str(), SMUDGED);
			EndPanel();
			ImGui::SameLine(0, kGap);
			Panel("pressInfo", { 0, 0 });
			std::string res; { std::lock_guard lk(g_resMtx); res = g_result; }
			if (!res.empty()) {   // the run's result, as the preview's step title and hint
				const auto nl = res.find('\n');
				Section(res.substr(0, nl).c_str(), nullptr, true);
				if (nl != std::string::npos) Note(res.c_str() + nl + 1, ImGui::GetStyleColorVec4(ImGuiCol_Text));
			} else {
				Section(T("The press is ready"), nullptr, true);
				Note(T("Pick a book and how many copies, then start printing. A run is four steps at the press, and how well you do each sets the copies' grade."), ImGui::GetStyleColorVec4(ImGuiCol_Text));
				ImGui::Dummy({ 0, 10 });
				static const char* kStep[4][2] = {
					{ N_("Ink the type"), N_("Roll ink over the raised type. Even it out, don't flood it: badly inked type smudges every copy.") },
					{ N_("Lay the paper"), N_("Set a sheet on the inked type, square to it. Each copy is a sheet of its own.") },
					{ N_("Pull the press"), N_("Haul the bar round and let go in the gold band, twice.") },
					{ N_("Bind the book"), N_("Punch the holes, sew them, cut the cover along the scored line, paste it, set the book on and fold the leather over.") } };
				for (int i = 0; i < 4; ++i) {
					// a numeral in a ring, its step beside it
					const ImVec2 p = ImGui::GetCursorScreenPos();
					const float  r = 15, fh2 = ImGui::GetTextLineHeight();
					auto* dl = ImGui::GetWindowDrawList();
					dl->AddCircle({ p.x + r, p.y + r }, r, Col(GOLD, .8f), 32, 1.5f);
					const std::string num = std::to_string(i + 1);
					ImGui::PushFont(overlay::GetFonts().head);
					const ImVec2 ns = ImGui::CalcTextSize(num.c_str());
					dl->AddText(overlay::GetFonts().head, overlay::GetFonts().head->FontSize, { p.x + r - ns.x / 2, p.y + r - ns.y / 2 - 1 }, Col(GOLD), num.c_str());
					ImGui::PopFont();
					ImGui::SetCursorScreenPos({ p.x + r * 2 + 16, p.y + r - fh2 * .5f - 9 });
					ImGui::BeginGroup();
					ImGui::PushFont(overlay::GetFonts().head); ImGui::TextUnformatted(T(kStep[i][0])); ImGui::PopFont();
					Note(T(kStep[i][1]));
					ImGui::EndGroup();
					ImGui::Dummy({ 0, 10 });
				}
			}
			// the credits, at the foot
			const char* credit = T("Press model: \"Colonial Printing Press\" by morzenmebs, CC BY 4.0, reduced, split into working parts and retextured. Ink roller, binding tools and hide made for this mod. Book covers and leather texture are vanilla Skyrim.");
			const float ch = ImGui::CalcTextSize(credit, nullptr, false, ImGui::GetContentRegionAvail().x).y;
			ImGui::SetCursorPosY(std::max(ImGui::GetCursorPosY() + 10, ImGui::GetWindowHeight() - ch - kPad));
			Note(credit);
			EndPanel();
		}
	}

	void ShowResult(const std::string& r) { std::lock_guard lk(g_resMtx); g_result = r; }

	void OnOpen(std::string_view tab)
	{
		g_tab = tab;
		g_close = false;
		g_have = false;
		// the save's state with real gold, materials and the market week, read on the game thread
		SKSE::GetTaskInterface()->AddTask([] {
			auto s = sync::ForPage();
			std::lock_guard lk(g_bootMtx);
			g_boot = std::move(s);
		});
	}

	void OnClose()
	{
		g_reading = false;
		if (g_have) Save();
		g_have = false;
	}

	bool Draw()
	{
		if (!g_have) {
			std::lock_guard lk(g_bootMtx);
			if (!g_boot.empty()) {
				S = json::parse(g_boot, nullptr, false);
				g_boot.clear();
				if (!S.is_object()) S = json::object();
				for (const char* k : { "drafts", "lib", "stock" }) if (!S[k].is_array()) S[k] = json::array();
				for (const char* k : { "sold", "everSold", "inv" }) if (!S[k].is_object()) S[k] = json::object();
				g_have = true;
			}
		}
		const auto& io = ImGui::GetIO();
		const ImVec2 size{ std::min(io.DisplaySize.x * .9f, 1500.f), std::min(io.DisplaySize.y * .9f, 980.f) };
		ImGui::SetNextWindowPos(io.DisplaySize * .5f, ImGuiCond_Always, { .5f, .5f });
		ImGui::SetNextWindowSize(size, ImGuiCond_Always);
		bool open = true;
		ImGui::Begin("Hearthquill", &open, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoTitleBar);
		// header: the brand and its tagline, the purse and the reputation at the right; then the tabs
		{
			auto* dl = ImGui::GetWindowDrawList();
			const ImVec2 o = ImGui::GetCursorScreenPos();
			const float  right = o.x + ImGui::GetContentRegionAvail().x;
			ImFont* fb = overlay::GetFonts().headBig; ImFont* fu = overlay::GetFonts().ui; ImFont* fg = overlay::GetFonts().uiBig;
			const float base = o.y + fb->FontSize;   // the line the header's words stand on
			dl->AddText(fb, fb->FontSize, o, Col(GOLD), "HEARTHQUILL");
			const float bw = fb->CalcTextSizeA(fb->FontSize, FLT_MAX, 0, "HEARTHQUILL").x;
			dl->AddText(fu, fu->FontSize, { o.x + bw + 18, base - fu->FontSize - 3 }, Col(DIM), T("Write, bind, print and sell your own books"));
			if (g_have) {
				const int  l = Level();
				const bool top = l + 1 >= 10;
				char rank[96];
				std::snprintf(rank, sizeof rank, T("%s  \xC2\xB7  level %d"), T(kLevelName[l]), l + 1);
				const std::string gold = F("%s gold", Num(S.value("gold", 0)).c_str());
				const float rw = fu->CalcTextSizeA(fu->FontSize, FLT_MAX, 0, rank).x, gw = fg->CalcTextSizeA(fg->FontSize, FLT_MAX, 0, gold.c_str()).x;
				const float barW = std::max(rw, 220.f), x1 = right, x0 = x1 - barW;
				dl->AddText(fg, fg->FontSize, { x0 - gw - 28, base - fg->FontSize - 1 }, Col(ImGui::GetStyleColorVec4(ImGuiCol_Text)), gold.c_str());
				dl->AddText(fu, fu->FontSize, { x1 - rw, o.y + 2 }, Col(DIM), rank);
				// the way to the next level
				const int   xp = S.value("xp", 0), lo = kLevelXp[l], hi = top ? lo : kLevelXp[l + 1];
				const float f = top ? 1.f : std::clamp(static_cast<float>(xp - lo) / std::max(1, hi - lo), 0.f, 1.f);
				const float by = base - 8;
				dl->AddRectFilled({ x0, by }, { x1, by + 5 }, Col(GOLD, .14f));
				dl->AddRectFilled({ x0, by }, { x0 + barW * f, by + 5 }, Col(GOLD));
				if (ImGui::IsMouseHoveringRect({ x0, o.y }, { x1, by + 6 })) {
					if (top) ImGui::SetTooltip(T("The highest reputation there is."));
					else ImGui::SetTooltip(T("%d / %d reputation to %s"), xp, hi, T(kLevelName[l + 1]));
				}
			}
			ImGui::Dummy({ 0, fb->FontSize + 10 });
		}
		{   // the tabs: words, the open one in gold and underlined
			auto* dl = ImGui::GetWindowDrawList();
			for (auto& t : TABS) {
				const bool on = g_tab == t[0];
				std::string label = T(t[1]);
				if (std::string(t[0]) == "lib" && g_have) label += " (" + std::to_string(S["lib"].size()) + ")";
				for (auto& c : label) if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 32);   // (a-z only: UTF-8 letters left whole)
				const ImVec2 ts = ImGui::CalcTextSize(label.c_str()), p = ImGui::GetCursorScreenPos();
				ImGui::PushID(t[0]);
				if (ImGui::InvisibleButton("tab", { ts.x, ts.y + 12 })) g_tab = t[0];
				const bool hov = ImGui::IsItemHovered();
				ImGui::PopID();
				dl->AddText({ p.x, p.y + 2 }, on ? Col(GOLD) : Col(ImGui::GetStyleColorVec4(ImGuiCol_Text), hov ? 1.f : .7f), label.c_str());
				if (on) dl->AddRectFilled({ p.x, p.y + ts.y + 9 }, { p.x + ts.x, p.y + ts.y + 12 }, Col(GOLD));
				ImGui::SameLine(0, 34);
			}
			ImGui::NewLine();
			const ImVec2 p = ImGui::GetCursorScreenPos();
			const float  ly = p.y - ImGui::GetStyle().ItemSpacing.y;
			dl->AddLine({ p.x, ly }, { p.x + ImGui::GetContentRegionAvail().x, ly }, Col(ImGui::GetStyleColorVec4(ImGuiCol_Border)));
			ImGui::Dummy({ 0, 6 });
		}
		if (!g_have) ImGui::TextColored(DIM, T("Opening your books..."));
		else if (g_tab == "desk") TabDesk();
		else if (g_tab == "prev") TabPreview();
		else if (g_tab == "bind") TabBind();
		else if (g_tab == "lib") TabLib();
		else if (g_tab == "sound") TabSound();
		else TabPrint();
		if (!g_toast.empty() && ImGui::GetTime() - g_toastAt < 3.5) {
			const ImVec2 p{ io.DisplaySize.x / 2, io.DisplaySize.y * .5f + size.y / 2 - 60 };
			const ImVec2 ts = ImGui::CalcTextSize(g_toast.c_str());
			auto* dl = ImGui::GetForegroundDrawList();
			dl->AddRectFilled(p - ImVec2(ts.x / 2 + 18, 12), p + ImVec2(ts.x / 2 + 18, ts.y + 12), ImGui::GetColorU32(ImVec4(.09f, .067f, .047f, .95f)));
			dl->AddRect(p - ImVec2(ts.x / 2 + 18, 12), p + ImVec2(ts.x / 2 + 18, ts.y + 12), ImGui::GetColorU32(GOLD));
			dl->AddText(p - ImVec2(ts.x / 2, 0), ImGui::GetColorU32(ImGuiCol_Text), g_toast.c_str());
		}
		ImGui::End();
		DrawReader();
		if (ImGui::IsKeyPressed(ImGuiKey_Escape) && !io.WantTextInput) { if (g_reading) g_reading = false; else open = false; }
		return open && !g_close;
	}
}
