#include "Editor.h"

#include "Book.h"

#define IMGUI_DEFINE_MATH_OPERATORS
#include <imgui.h>
#include <imgui_internal.h>

#include <regex>

namespace hq::editor
{
	namespace
	{
		// ---------------------------------------------------------------- UTF-8
		std::u32string Dec(const std::string& s)
		{
			std::u32string o;
			for (std::size_t i = 0; i < s.size();) {
				const unsigned char c = s[i];
				char32_t            cp = c;
				int                 n = 1;
				if (c >= 0xF0 && i + 3 < s.size() + 0) { cp = (c & 7) << 18 | (s[i + 1] & 63) << 12 | (s[i + 2] & 63) << 6 | (s[i + 3] & 63); n = 4; }
				else if (c >= 0xE0 && i + 2 < s.size()) { cp = (c & 15) << 12 | (s[i + 1] & 63) << 6 | (s[i + 2] & 63); n = 3; }
				else if (c >= 0xC0 && i + 1 < s.size()) { cp = (c & 31) << 6 | (s[i + 1] & 63); n = 2; }
				o += cp; i += n;
			}
			return o;
		}
		void Enc(std::string& o, char32_t c)
		{
			if (c < 0x80) o += static_cast<char>(c);
			else if (c < 0x800) { o += static_cast<char>(0xC0 | c >> 6); o += static_cast<char>(0x80 | (c & 63)); }
			else if (c < 0x10000) { o += static_cast<char>(0xE0 | c >> 12); o += static_cast<char>(0x80 | (c >> 6 & 63)); o += static_cast<char>(0x80 | (c & 63)); }
			else { o += static_cast<char>(0xF0 | c >> 18); o += static_cast<char>(0x80 | (c >> 12 & 63)); o += static_cast<char>(0x80 | (c >> 6 & 63)); o += static_cast<char>(0x80 | (c & 63)); }
		}

		// the preview's inline(): only <b> and <i> become formatting; other tags are dropped; the rest is text
		void Inline(Para& p, const std::string& str)
		{
			static const std::regex re(R"(<(\/?)(b|i)>|<[^>]*>)", std::regex::ECMAScript | std::regex::icase);
			std::vector<char> stack;
			auto b = [&] { return std::find(stack.begin(), stack.end(), 'b') != stack.end(); };
			auto i = [&] { return std::find(stack.begin(), stack.end(), 'i') != stack.end(); };
			auto txt = [&](const std::string& t) { for (char32_t c : Dec(t)) p.ch.push_back({ c == U' ' ? U' ' : c, b(), i() }); };
			std::size_t last = 0;
			for (auto it = std::sregex_iterator(str.begin(), str.end(), re); it != std::sregex_iterator(); ++it) {
				txt(str.substr(last, it->position() - last));
				last = it->position() + it->length();
				if ((*it)[2].matched) {
					const char tg = static_cast<char>(std::tolower(static_cast<unsigned char>(it->str(2)[0])));
					if (it->str(1).empty()) stack.push_back(tg);
					else if (!stack.empty() && stack.back() == tg) stack.pop_back();
				}
			}
			txt(str.substr(last));
		}

		// layout of the page: the preview's .ed CSS (16px/1.5 IM Fell English, padding 16 20, paragraphs .35em apart;
		// headings 24px/1.2 with .3em around; page breaks a dashed rule with "Page break" and .8em around)
		constexpr float kPadX = 20, kPadY = 16, kBody = 16, kHead = 24;
		struct Line { int p, k0, k1; float y, h, x0, px; };
		struct Lay
		{
			std::vector<Line>               lines;
			std::vector<std::vector<float>> x;   // per paragraph, x of each char's left edge and one past the end
			float                           height = 0;
		};

		float CharW(ImFont* f, float px, char32_t c)
		{
			if (!f) return px * .5f;
			const auto* g = f->FindGlyph(static_cast<ImWchar>(c < 0x10000 ? c : '?'));
			return g ? g->AdvanceX * px / f->FontSize : px * .5f;
		}

		Lay LayoutDocFresh(const Doc& d, float W, const Fonts& f)
		{
			Lay L;
			L.x.resize(d.size());
			float y = kPadY;
			const float em = book::Em();
			for (int p = 0; p < static_cast<int>(d.size()); ++p) {
				const Para& P = d[p];
				if (P.pb) {
					y += kBody * .8f;
					L.lines.push_back({ p, 0, 0, y, 20, kPadX, kBody });
					L.x[p] = { kPadX };
					y += 20 + kBody * .8f;
					continue;
				}
				const float css = P.h ? kHead : kBody, px = css * em, lh = P.h ? kHead * 1.2f : kBody * 1.5f;
				if (P.h) y += kHead * .3f;
				auto& xs = L.x[p];
				xs.assign(P.ch.size() + 1, 0);
				std::vector<float> w(P.ch.size());
				for (std::size_t k = 0; k < P.ch.size(); ++k)
					w[k] = CharW(P.ch[k].i && f.italic ? f.italic : f.regular, px, P.ch[k].c) * (P.ch[k].b ? 1.06f : 1.f);
				int k0 = 0;
				const int n = static_cast<int>(P.ch.size());
				const float maxW = W - 2 * kPadX;
				do {
					// fit as many characters as the width allows, breaking after the last space that fits
					float run = 0; int k = k0, brk = -1;
					while (k < n && run + w[k] <= maxW) { if (P.ch[k].c == U' ') brk = k + 1; run += w[k]; ++k; }
					int k1 = k >= n ? n : brk > k0 ? brk : std::max(k, k0 + 1);
					float lw = 0;
					for (int q = k0; q < k1; ++q) lw += w[q];
					float tw = lw;
					for (int q = k1 - 1; q >= k0 && P.ch[q].c == U' '; --q) tw -= w[q];   // trailing spaces don't count for centring
					const float x0 = kPadX + (P.c ? std::max(0.f, (maxW - tw) / 2) : 0);
					float x = x0;
					for (int q = k0; q < k1; ++q) { xs[q] = x; x += w[q]; }
					xs[k1] = x;
					L.lines.push_back({ p, k0, k1, y, lh, x0, px });
					y += lh;
					k0 = k1;
				} while (k0 < n);
				y += P.h ? kHead * .3f : kBody * .35f;
			}
			L.height = y + kPadY;
			return L;
		}
		// laid out again only when the text, the width or the fonts change (it was laid out twice a frame, every frame:
		// a long book made the desk crawl). Keyed on a quick hash of the whole document.
		const Lay& LayoutDoc(const Doc& d, float W, const Fonts& f)
		{
			static Lay         s_lay;
			static std::size_t s_key = 0;
			std::size_t h = 1469598103934665603ull;
			auto mix = [&](std::size_t v) { h = (h ^ v) * 1099511628211ull; };
			mix(d.size()); mix(std::hash<float>{}(W)); mix(reinterpret_cast<std::size_t>(f.regular)); mix(reinterpret_cast<std::size_t>(f.italic));
			mix(std::hash<float>{}(book::Em()));
			for (const auto& P : d) {
				mix(P.ch.size() * 8 + (P.pb ? 1 : 0) + (P.h ? 2 : 0) + (P.c ? 4 : 0));
				for (const auto& c : P.ch) mix(static_cast<std::size_t>(c.c) * 4 + (c.b ? 1 : 0) + (c.i ? 2 : 0));
			}
			if (h != s_key || s_lay.lines.empty()) { s_lay = LayoutDocFresh(d, W, f); s_key = h; }
			return s_lay;
		}

		int LineOf(const Lay& L, int p, int k)
		{
			int best = 0;
			for (int i = 0; i < static_cast<int>(L.lines.size()); ++i) {
				const auto& l = L.lines[i];
				if (l.p != p) continue;
				best = i;
				if (k < l.k1 || (k == l.k1 && i + 1 < static_cast<int>(L.lines.size()) && L.lines[i + 1].p != p)) return i;
			}
			return best;
		}
	}

	// ---------------------------------------------------------------- markup in / out
	Doc Parse(const std::string& markupIn)
	{
		std::string m = std::regex_replace(markupIn, std::regex("\r"), "");
		m = std::regex_replace(m, std::regex(R"(\s*\[pagebreak\]\s*)", std::regex::icase), "\n[pagebreak]\n");
		static const std::regex open(R"(<p\s+align\s*=\s*['"]?center['"]?\s*>)", std::regex::icase), close(R"(<\/p>)", std::regex::icase),
			font(R"(<font\s+size\s*=\s*['"]?(\d+)['"]?\s*>)", std::regex::icase), pb(R"(^\[pagebreak\]$)", std::regex::icase);
		Doc  d;
		bool center = false;
		std::size_t a = 0;
		while (true) {
			const auto nl = m.find('\n', a);
			std::string line = m.substr(a, nl == std::string::npos ? std::string::npos : nl - a);
			std::string trimmed = line;
			trimmed.erase(0, trimmed.find_first_not_of(" \t"));
			trimmed.erase(trimmed.find_last_not_of(" \t") + 1);
			Para P;
			if (std::regex_match(trimmed, pb)) P.pb = true;
			else {
				const bool o = std::regex_search(line, open), c = std::regex_search(line, close);
				if (o) center = true;
				if (center) P.c = true;
				std::smatch fm;
				if (std::regex_search(line, fm, font) && std::stoi(fm.str(1)) >= 28) P.h = true;
				if (c) center = false;
				Inline(P, line);
			}
			d.push_back(std::move(P));
			if (nl == std::string::npos) break;
			a = nl + 1;
		}
		if (d.empty()) d.push_back({});
		return d;
	}

	std::string Serialize(const Doc& d)
	{
		std::string out;
		for (std::size_t p = 0; p < d.size(); ++p) {
			if (p) out += '\n';
			const Para& P = d[p];
			if (P.pb) { out += "[pagebreak]"; continue; }
			std::string t;
			// bold runs on the outside, italic runs inside them: <b>bold <i>both</i> bold</b>, as the preview's DOM nests them
			auto italics = [&](std::size_t a, std::size_t b2) {
				std::string o;
				for (std::size_t k = a; k < b2;) {
					const bool i = P.ch[k].i;
					std::string run;
					while (k < b2 && P.ch[k].i == i) Enc(run, P.ch[k++].c);
					o += i ? "<i>" + run + "</i>" : run;
				}
				return o;
			};
			for (std::size_t k = 0; k < P.ch.size();) {
				const bool b = P.ch[k].b;
				const std::size_t a = k;
				while (k < P.ch.size() && P.ch[k].b == b) ++k;
				t += b ? "<b>" + italics(a, k) + "</b>" : italics(a, k);
			}
			if (P.h && !t.empty()) t = "<font size='32'>" + t + "</font>";
			if (P.c) t = "<p align='center'>" + t + "</p>";
			out += t;
		}
		return out;
	}

	std::size_t Visible(const Doc& d)
	{
		std::size_t n = d.empty() ? 0 : d.size() - 1;   // the newlines between lines
		for (auto& p : d) if (!p.pb) n += p.ch.size();
		return n;
	}

	// ---------------------------------------------------------------- editing
	std::pair<Editor::Pos, Editor::Pos> Editor::Sel() const
	{
		const bool before = anc.p < cur.p || (anc.p == cur.p && anc.k < cur.k);
		return before ? std::pair{ anc, cur } : std::pair{ cur, anc };
	}
	void Editor::Push()
	{
		undo.push_back({ doc, cur, anc });
		if (undo.size() > 200) undo.erase(undo.begin());
		redo.clear();
	}
	void Editor::Changed() { text = Serialize(doc); scrollToCaret = true; blink = ImGui::GetTime(); }

	void Editor::Load(const std::string& markup)
	{
		if (markup == text && !doc.empty()) return;
		doc = Parse(markup);
		text = Serialize(doc);
		cur = anc = { static_cast<int>(doc.size()) - 1, static_cast<int>(doc.back().ch.size()) };
		undo.clear(); redo.clear();
		src = false;
	}

	void Editor::DeleteSel()
	{
		if (!HasSel()) return;
		auto [a, b] = Sel();
		Para& A = doc[a.p];
		if (a.p == b.p) A.ch.erase(A.ch.begin() + a.k, A.ch.begin() + b.k);
		else {
			A.ch.erase(A.ch.begin() + a.k, A.ch.end());
			if (!doc[b.p].pb) A.ch.insert(A.ch.end(), doc[b.p].ch.begin() + b.k, doc[b.p].ch.end());
			if (A.pb && !A.ch.empty()) A.pb = false;
			doc.erase(doc.begin() + a.p + 1, doc.begin() + b.p + 1);
		}
		cur = anc = a;
	}

	void Editor::Insert(const std::u32string& s)
	{
		DeleteSel();
		bool b = typeB, i = typeI;
		if (!typeSet) {   // type in the style of the character before the caret
			const Para& P = doc[cur.p];
			if (cur.k > 0 && cur.k <= static_cast<int>(P.ch.size())) { b = P.ch[cur.k - 1].b; i = P.ch[cur.k - 1].i; }
			else if (!P.ch.empty()) { b = P.ch[0].b; i = P.ch[0].i; }
			else b = i = false;
		}
		for (char32_t c : s) {
			if (c == U'\r') continue;
			if (c == U'\n') {   // a new paragraph; it isn't a heading (the preview drops .h on Enter) or a page break
				Para& P = doc[cur.p];
				Para  N;
				N.c = P.c;
				if (!P.pb) N.ch.assign(P.ch.begin() + cur.k, P.ch.end()), P.ch.erase(P.ch.begin() + cur.k, P.ch.end());
				doc.insert(doc.begin() + cur.p + 1, std::move(N));
				++cur.p; cur.k = 0;
				continue;
			}
			Para& P = doc[cur.p];
			if (P.pb) { P.pb = false; P.ch.clear(); cur.k = 0; }
			P.ch.insert(P.ch.begin() + cur.k, Ch{ c == U'\t' ? U' ' : c, b, i });
			++cur.k;
		}
		anc = cur;
	}

	void Editor::ToggleInline(bool bold)
	{
		if (!HasSel()) {   // no selection: the style of what's typed next
			if (!typeSet) {
				const Para& P = doc[cur.p];
				typeB = cur.k > 0 && cur.k <= static_cast<int>(P.ch.size()) && P.ch[cur.k - 1].b;
				typeI = cur.k > 0 && cur.k <= static_cast<int>(P.ch.size()) && P.ch[cur.k - 1].i;
			}
			(bold ? typeB : typeI) = !(bold ? typeB : typeI);
			typeSet = true;
			return;
		}
		Push();
		auto [a, b] = Sel();
		bool all = true;   // all of it already bold -> unbold, as execCommand does
		for (int p = a.p; p <= b.p; ++p)
			for (int k = p == a.p ? a.k : 0; k < (p == b.p ? b.k : static_cast<int>(doc[p].ch.size())); ++k)
				all = all && (bold ? doc[p].ch[k].b : doc[p].ch[k].i);
		for (int p = a.p; p <= b.p; ++p)
			for (int k = p == a.p ? a.k : 0; k < (p == b.p ? b.k : static_cast<int>(doc[p].ch.size())); ++k)
				(bold ? doc[p].ch[k].b : doc[p].ch[k].i) = !all;
		Changed();
	}

	void Editor::ToggleBlock(bool heading)
	{
		Push();
		auto [a, b] = Sel();
		bool all = true;
		for (int p = a.p; p <= b.p; ++p) if (!doc[p].pb) all = all && (heading ? doc[p].h : doc[p].c);
		for (int p = a.p; p <= b.p; ++p) if (!doc[p].pb) (heading ? doc[p].h : doc[p].c) = !all;
		Changed();
	}

	void Editor::PageBreak()
	{
		Push();
		Insert(U"\n");   // split at the caret, then a page break between the halves
		Para pb; pb.pb = true;
		doc.insert(doc.begin() + cur.p, pb);
		++cur.p; cur.k = 0; anc = cur;
		Changed();
	}

	std::string Editor::Copy() const
	{
		auto [a, b] = Sel();
		std::string o;
		for (int p = a.p; p <= b.p; ++p) {
			if (p > a.p) o += '\n';
			if (doc[p].pb) continue;
			for (int k = p == a.p ? a.k : 0; k < (p == b.p ? b.k : static_cast<int>(doc[p].ch.size())); ++k) Enc(o, doc[p].ch[k].c);
		}
		return o;
	}

	// ---------------------------------------------------------------- drawing + input
	bool Editor::Draw(const char* id, float height, const Fonts& f, std::size_t limit)
	{
		ImGui::PushID(id);
		bool changed = false;
		const std::string before = text;
		// toolbar (.tools): Heading, Centre, Bold, Italic, Page break, Show tags
		auto tool = [&](const char* label, bool on) {
			if (on) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(.847f, .706f, .416f, .30f));
			const bool r = ImGui::Button(label);   // (the height of every other button)
			if (on) ImGui::PopStyleColor();
			ImGui::SameLine();
			return r;
		};
		const Para& cp = doc[std::clamp(cur.p, 0, static_cast<int>(doc.size()) - 1)];
		const bool  onB = typeSet ? typeB : (cur.k > 0 && cur.k <= static_cast<int>(cp.ch.size()) && cp.ch[cur.k - 1].b);
		const bool  onI = typeSet ? typeI : (cur.k > 0 && cur.k <= static_cast<int>(cp.ch.size()) && cp.ch[cur.k - 1].i);
		if (!src) {
			if (tool(T("Heading"), cp.h)) ToggleBlock(true);
			if (tool(T("Centre"), cp.c)) ToggleBlock(false);
			if (tool(T("Bold"), onB)) ToggleInline(true);
			if (tool(T("Italic"), onI)) ToggleInline(false);
			if (tool(T("Page break"), false)) PageBreak();
		}
		if (tool(T("Show tags"), src)) {
			if (!src) { srcText = text; src = true; }
			else { Push(); doc = Parse(srcText); cur = anc = {}; Changed(); src = false; }
		}
		ImGui::NewLine();
		if (src) {   // the markup itself, as the preview's source mode
			auto cb = [](ImGuiInputTextCallbackData* d) -> int {
				if (d->EventFlag == ImGuiInputTextFlags_CallbackResize) { auto* s = static_cast<std::string*>(d->UserData); s->resize(d->BufTextLen); d->Buf = s->data(); }
				return 0;
			};
			const std::size_t before = srcText.size();
			if (ImGui::InputTextMultiline("##src", srcText.data(), srcText.capacity() + 1, { -1, height - 50 }, ImGuiInputTextFlags_CallbackResize, cb, &srcText)) {
				doc = Parse(srcText); text = Serialize(doc); changed = true;
				// (in the tags view: a few characters a frame is typing, a lump is a paste)
				if (srcText.size() > before) { const double d = static_cast<double>(srcText.size() - before); (d > 8 ? pasted : typed) += d; lastKey = ImGui::GetTime(); }
			}
			ImGui::PopID();
			return changed;
		}

		// the page (.ed): parchment, IM Fell English, scrolls
		ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(.925f, .863f, .714f, 1));
		ImGui::BeginChild("page", { -1, height - 50 }, true, ImGuiWindowFlags_NoMove);
		auto*        dl = ImGui::GetWindowDrawList();
		const float  W = ImGui::GetContentRegionAvail().x + ImGui::GetStyle().WindowPadding.x * 2;
		const ImVec2 o = ImGui::GetCursorScreenPos() - ImGui::GetStyle().WindowPadding;
		const Lay&   L = LayoutDoc(doc, W, f);
		{   // the parchment gradient over the whole visible page
			const ImVec2 wp = ImGui::GetWindowPos(), ws = ImGui::GetWindowSize();
			dl->AddRectFilledMultiColor(wp, wp + ws, IM_COL32(0xec, 0xdc, 0xb6, 255), IM_COL32(0xec, 0xdc, 0xb6, 255), IM_COL32(0xe2, 0xcf, 0xa3, 255), IM_COL32(0xe2, 0xcf, 0xa3, 255));
		}
		ImGui::InvisibleButton("##area", { std::max(1.f, W - ImGui::GetStyle().WindowPadding.x * 2), std::max(L.height, height - 60) });
		const bool hovered = ImGui::IsItemHovered(), clicked = ImGui::IsItemActivated();
		auto& io = ImGui::GetIO();
		auto hit = [&](ImVec2 m) -> Pos {
			const ImVec2 l = m - o;
			int li = 0;
			for (int i = 0; i < static_cast<int>(L.lines.size()); ++i) if (l.y >= L.lines[i].y) li = i;
			const auto& ln = L.lines[li];
			const auto& xs = L.x[ln.p];
			int k = ln.k0;
			while (k < ln.k1 && k + 1 < static_cast<int>(xs.size()) && l.x > (xs[k] + xs[k + 1]) / 2) ++k;
			if (k == ln.k1 && ln.k1 > ln.k0 && li + 1 < static_cast<int>(L.lines.size()) && L.lines[li + 1].p == ln.p && doc[ln.p].ch[k - 1].c == U' ') --k;   // stay on this line
			return { ln.p, k };
		};
		if (clicked) {
			focused = true; dragging = true; typeSet = false; wantX = -1;
			cur = hit(io.MousePos);
			if (!io.KeyShift) anc = cur;
			if (ImGui::IsMouseDoubleClicked(0) && !doc[cur.p].pb) {   // a word
				const auto& ch = doc[cur.p].ch;
				int a = cur.k, b = cur.k;
				while (a > 0 && ch[a - 1].c != U' ') --a;
				while (b < static_cast<int>(ch.size()) && ch[b].c != U' ') ++b;
				anc = { cur.p, a }; cur = { cur.p, b };
			}
			blink = ImGui::GetTime();
		} else if (dragging && io.MouseDown[0]) cur = hit(io.MousePos);
		if (!io.MouseDown[0]) dragging = false;
		if (io.MouseClicked[0] && !hovered && !ImGui::IsAnyItemHovered()) focused = false;
		if (auto& g = *ImGui::GetCurrentContext(); g.ActiveId && g.ActiveId == g.InputTextState.ID) focused = false;   // a text box (title, author) took the keys

		if (focused) {
			ImGui::GetCurrentContext()->WantTextInputNextFrame = 1;   // the menu key and Esc type into the book, as in a text box
			const bool ctrl = io.KeyCtrl, shift = io.KeyShift;
			auto key = [&](ImGuiKey k) { return ImGui::IsKeyPressed(k, true); };
			auto move = [&](Pos p) { cur = p; if (!shift) anc = cur; typeSet = false; blink = ImGui::GetTime(); scrollToCaret = true; };
			auto edit = [&](auto fn) { Push(); fn(); Changed(); typeSet = false; };
			// typed characters (nobody else reads them while the book is focused)
			if (!io.InputQueueCharacters.empty() && !ctrl) {
				std::u32string s;
				for (ImWchar c : io.InputQueueCharacters) if (c >= 0x20) s += static_cast<char32_t>(c);
				io.InputQueueCharacters.resize(0);
				const std::size_t room = limit > Visible(doc) ? limit - Visible(doc) : 0;
				if (s.size() > room + (HasSel() ? 1u : 0u)) s.resize(room);
				if (!s.empty()) { Push(); const bool ts = typeSet; Insert(s); typeSet = ts; Changed(); typed += static_cast<double>(s.size()); lastKey = ImGui::GetTime(); }
			}
			if (key(ImGuiKey_Enter) || key(ImGuiKey_KeypadEnter)) { if (Visible(doc) < limit) { edit([&] { Insert(U"\n"); }); typed += 1; lastKey = ImGui::GetTime(); } }
			if (key(ImGuiKey_Backspace)) {
				if (HasSel()) edit([&] { DeleteSel(); });
				else if (cur.k > 0) edit([&] { doc[cur.p].ch.erase(doc[cur.p].ch.begin() + --cur.k); anc = cur; });
				else if (cur.p > 0) edit([&] {
					Para& A = doc[cur.p - 1];
					const int k = A.pb ? 0 : static_cast<int>(A.ch.size());
					if (A.pb) { doc.erase(doc.begin() + cur.p - 1); --cur.p; cur.k = 0; }   // a page break before: remove it
					else { A.ch.insert(A.ch.end(), doc[cur.p].ch.begin(), doc[cur.p].ch.end()); doc.erase(doc.begin() + cur.p); --cur.p; cur.k = k; }
					anc = cur;
				});
			}
			if (key(ImGuiKey_Delete)) {
				if (HasSel()) edit([&] { DeleteSel(); });
				else if (doc[cur.p].pb) edit([&] { if (doc.size() > 1) doc.erase(doc.begin() + cur.p); cur.p = std::min(cur.p, static_cast<int>(doc.size()) - 1); cur.k = 0; anc = cur; });
				else if (cur.k < static_cast<int>(doc[cur.p].ch.size())) edit([&] { doc[cur.p].ch.erase(doc[cur.p].ch.begin() + cur.k); });
				else if (cur.p + 1 < static_cast<int>(doc.size())) edit([&] {
					Para& B = doc[cur.p + 1];
					if (!B.pb) doc[cur.p].ch.insert(doc[cur.p].ch.end(), B.ch.begin(), B.ch.end());
					doc.erase(doc.begin() + cur.p + 1);
				});
			}
			const int nP = static_cast<int>(doc.size());
			const int len = static_cast<int>(doc[cur.p].ch.size());
			if (key(ImGuiKey_LeftArrow)) {
				if (HasSel() && !shift) move(Sel().first);
				else if (ctrl) { int k = cur.k; const auto& c = doc[cur.p].ch; while (k > 0 && c[k - 1].c == U' ') --k; while (k > 0 && c[k - 1].c != U' ') --k; move(k == cur.k && cur.p > 0 ? Pos{ cur.p - 1, static_cast<int>(doc[cur.p - 1].ch.size()) } : Pos{ cur.p, k }); }
				else move(cur.k > 0 ? Pos{ cur.p, cur.k - 1 } : cur.p > 0 ? Pos{ cur.p - 1, static_cast<int>(doc[cur.p - 1].ch.size()) } : cur);
				wantX = -1;
			}
			if (key(ImGuiKey_RightArrow)) {
				if (HasSel() && !shift) move(Sel().second);
				else if (ctrl) { int k = cur.k; const auto& c = doc[cur.p].ch; const int n = static_cast<int>(c.size()); while (k < n && c[k].c != U' ') ++k; while (k < n && c[k].c == U' ') ++k; move(k == cur.k && cur.p + 1 < nP ? Pos{ cur.p + 1, 0 } : Pos{ cur.p, k }); }
				else move(cur.k < len ? Pos{ cur.p, cur.k + 1 } : cur.p + 1 < nP ? Pos{ cur.p + 1, 0 } : cur);
				wantX = -1;
			}
			auto vert = [&](int lines) {
				const int li = LineOf(L, cur.p, cur.k);
				const auto& xs = L.x[cur.p];
				if (wantX < 0) wantX = cur.k < static_cast<int>(xs.size()) ? xs[cur.k] : kPadX;
				const int tl = std::clamp(li + lines, 0, static_cast<int>(L.lines.size()) - 1);
				const auto& ln = L.lines[tl];
				const float keepX = wantX;
				Pos p = hit(o + ImVec2(wantX, ln.y + 1));
				if (tl == li && lines < 0) p = { cur.p, 0 };
				if (tl == li && lines > 0) p = { cur.p, static_cast<int>(doc[cur.p].ch.size()) };
				move(p);
				wantX = keepX;
			};
			if (key(ImGuiKey_UpArrow)) vert(-1);
			if (key(ImGuiKey_DownArrow)) vert(1);
			if (key(ImGuiKey_PageUp)) vert(-static_cast<int>(height / 24));
			if (key(ImGuiKey_PageDown)) vert(static_cast<int>(height / 24));
			if (key(ImGuiKey_Home)) { const auto& ln = L.lines[LineOf(L, cur.p, cur.k)]; move(ctrl ? Pos{ 0, 0 } : Pos{ cur.p, ln.k0 }); wantX = -1; }
			if (key(ImGuiKey_End)) {
				const auto& ln = L.lines[LineOf(L, cur.p, cur.k)];
				int k = ln.k1;
				if (k > ln.k0 && k < len && doc[cur.p].ch[k - 1].c == U' ') --k;
				move(ctrl ? Pos{ nP - 1, static_cast<int>(doc.back().ch.size()) } : Pos{ cur.p, k });
				wantX = -1;
			}
			if (ctrl) {
				if (ImGui::IsKeyPressed(ImGuiKey_A, false)) { anc = { 0, 0 }; cur = { nP - 1, static_cast<int>(doc.back().ch.size()) }; }
				if (ImGui::IsKeyPressed(ImGuiKey_C, false) && HasSel()) ImGui::SetClipboardText(Copy().c_str());
				if (ImGui::IsKeyPressed(ImGuiKey_X, false) && HasSel()) { ImGui::SetClipboardText(Copy().c_str()); edit([&] { DeleteSel(); }); }
				if (ImGui::IsKeyPressed(ImGuiKey_V, false)) {
					if (const char* clip = ImGui::GetClipboardText()) {
						std::u32string s = Dec(clip);
						const std::size_t room = limit > Visible(doc) ? limit - Visible(doc) : 0;
						if (s.size() > room) s.resize(room);
						if (!s.empty()) { edit([&] { Insert(s); }); pasted += static_cast<double>(s.size()); lastKey = ImGui::GetTime(); }
					}
				}
				if (ImGui::IsKeyPressed(ImGuiKey_Z, true) && !undo.empty()) { redo.push_back({ doc, cur, anc }); doc = undo.back().d; cur = undo.back().cur; anc = undo.back().anc; undo.pop_back(); Changed(); }
				if (ImGui::IsKeyPressed(ImGuiKey_Y, true) && !redo.empty()) { undo.push_back({ doc, cur, anc }); doc = redo.back().d; cur = redo.back().cur; anc = redo.back().anc; redo.pop_back(); Changed(); }
				if (ImGui::IsKeyPressed(ImGuiKey_B, false)) ToggleInline(true);
				if (ImGui::IsKeyPressed(ImGuiKey_I, false)) ToggleInline(false);
				if (ImGui::IsKeyPressed(ImGuiKey_S, false)) saveRequested = true;
			}
			cur.p = std::clamp(cur.p, 0, static_cast<int>(doc.size()) - 1);
			cur.k = std::clamp(cur.k, 0, static_cast<int>(doc[cur.p].ch.size()));
			anc.p = std::clamp(anc.p, 0, static_cast<int>(doc.size()) - 1);
			anc.k = std::clamp(anc.k, 0, static_cast<int>(doc[anc.p].ch.size()));
		}

		// draw (after input, with the layout of this frame's text)
		const Lay&  D = LayoutDoc(doc, W, f);
		const auto  ink = IM_COL32(0x3a, 0x27, 0x16, 255);
		const auto  sel = IM_COL32(0xd8, 0xb4, 0x6a, 110);
		auto [sa, sb] = Sel();
		const float scrollY = ImGui::GetScrollY(), viewH = ImGui::GetWindowHeight();
		for (const auto& ln : D.lines) {
			const ImVec2 lo = o + ImVec2(0, ln.y);
			if (ln.y + ln.h < scrollY - 50 || ln.y > scrollY + viewH + 50) continue;
			const Para& P = doc[ln.p];
			if (P.pb) {   // a dashed rule with "Page break" in the middle
				const float my = lo.y + ln.h / 2, mid = o.x + W / 2;
				const char* t = T("Page break");
				const float tw = f.ui ? f.ui->CalcTextSizeA(14, FLT_MAX, 0, t).x : 70;
				for (float x = o.x + kPadX; x < mid - tw / 2 - 10; x += 8) dl->AddLine({ x, my }, { std::min(x + 4, mid - tw / 2 - 10), my }, IM_COL32(0xa9, 0x8a, 0x5c, 255));
				for (float x = mid + tw / 2 + 10; x < o.x + W - kPadX; x += 8) dl->AddLine({ x, my }, { std::min(x + 4, o.x + W - kPadX), my }, IM_COL32(0xa9, 0x8a, 0x5c, 255));
				if (f.ui) dl->AddText(f.ui, 14, { mid - tw / 2, my - 8 }, IM_COL32(0x8a, 0x6a, 0x44, 255), t);
				if (HasSel() && ln.p > sa.p && ln.p < sb.p) dl->AddRectFilled(lo + ImVec2(kPadX, 0), lo + ImVec2(W - kPadX, ln.h), sel);
				continue;
			}
			const auto& xs = D.x[ln.p];
			if (HasSel())
				for (int k = ln.k0; k < ln.k1; ++k) {
					const bool in = (ln.p > sa.p || (ln.p == sa.p && k >= sa.k)) && (ln.p < sb.p || (ln.p == sb.p && k < sb.k));
					if (in) dl->AddRectFilled({ o.x + xs[k], lo.y }, { o.x + xs[k + 1], lo.y + ln.h }, sel);
				}
			const float top = lo.y + (ln.h - ln.px) / 2;
			for (int k = ln.k0; k < ln.k1; ++k) {
				const Ch& c = P.ch[k];
				if (c.c == U' ') continue;
				ImFont* font = c.i && f.italic ? f.italic : f.regular;
				if (!font) continue;
				std::string s; Enc(s, c.c);
				dl->AddText(font, ln.px, { o.x + xs[k], top }, ink, s.c_str());
				if (c.b) dl->AddText(font, ln.px, { o.x + xs[k] + .7f, top }, ink, s.c_str());
			}
		}
		// the caret
		if (focused && !HasSel() && std::fmod(ImGui::GetTime() - blink, 1.06) < .53) {
			const int   li = LineOf(D, cur.p, cur.k);
			const auto& ln = D.lines[li];
			const float x = cur.k < static_cast<int>(D.x[cur.p].size()) ? D.x[cur.p][cur.k] : kPadX;
			dl->AddLine(o + ImVec2(x, ln.y + 2), o + ImVec2(x, ln.y + ln.h - 2), ink, 1.5f);
		}
		if (scrollToCaret) {
			scrollToCaret = false;
			const auto& ln = D.lines[LineOf(D, cur.p, cur.k)];
			if (ln.y < scrollY) ImGui::SetScrollY(ln.y - 10);
			else if (ln.y + ln.h > scrollY + viewH - 20) ImGui::SetScrollY(ln.y + ln.h - viewH + 30);
		}
		ImGui::EndChild();
		ImGui::PopStyleColor();
		ImGui::PopID();
		return changed || text != before;
	}
}
