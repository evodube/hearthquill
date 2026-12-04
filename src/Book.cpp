#include "Book.h"

#include <imgui.h>

#include <cstdio>
#include <regex>
#include <unordered_map>

namespace hq::book
{
	namespace { float g_em = 1.f; }
	void  SetEm(float f) { g_em = f > .2f && f < 5.f ? f : 1.f; }
	float Em() { return g_em; }

	float EmFactorOf(const char* path)
	{
		std::FILE* f = std::fopen(path, "rb");
		if (!f) return 1.f;
		std::vector<unsigned char> b;
		unsigned char buf[65536]; std::size_t n;
		while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) b.insert(b.end(), buf, buf + n);
		std::fclose(f);
		auto u16 = [&](std::size_t o) { return o + 2 <= b.size() ? static_cast<unsigned>(b[o] << 8 | b[o + 1]) : 0u; };
		auto s16 = [&](std::size_t o) { return static_cast<int>(static_cast<std::int16_t>(u16(o))); };
		auto u32 = [&](std::size_t o) { return (std::size_t)u16(o) << 16 | u16(o + 2); };
		std::size_t head = 0, hhea = 0;
		for (unsigned i = 0, nt = u16(4); i < nt; ++i) {
			const std::size_t r = 12 + 16 * i;
			if (r + 16 > b.size()) break;
			const std::string tag(reinterpret_cast<const char*>(&b[r]), 4);
			if (tag == "head") head = u32(r + 8);
			if (tag == "hhea") hhea = u32(r + 8);
		}
		const unsigned upem = head ? u16(head + 18) : 0;
		const int asc = hhea ? s16(hhea + 4) : 0, desc = hhea ? s16(hhea + 6) : 0;
		return upem && asc - desc > 0 ? static_cast<float>(asc - desc) / static_cast<float>(upem) : 1.f;
	}

	std::vector<Tok> Tokenize(const std::string& t, const std::string* title, const std::string* author)
	{
		std::vector<Tok> out;
		struct { bool b = false, i = false, u = false, pEl = false; int size = 20; char align = 'j'; } st;
		auto push = [&](const std::string& w) { Tok k; k.s = w; k.b = st.b; k.i = st.i; k.u = st.u; k.size = st.size; k.align = st.align; out.push_back(k); };
		auto para = [&] { Tok k; k.t = Tok::Para; out.push_back(k); };
		auto words = [](const std::string& s, char sep2) {
			std::vector<std::string> w; std::string cur;
			for (char c : s) { if (c == ' ' || c == '\t' || c == sep2) { if (!cur.empty()) w.push_back(cur); cur.clear(); } else cur += c; }
			if (!cur.empty()) w.push_back(cur);
			return w;
		};
		if (title) {
			Tok sp; sp.size = 20; sp.align = 'c'; sp.sp = true; out.push_back(sp);
			for (auto& w : words(*title, '\n')) { Tok k; k.s = w; k.size = 38; k.align = 'c'; out.push_back(k); }
			para(); para();
			for (auto& w : words("by " + (author && !author->empty() ? *author : std::string("Anonymous")), '\n')) { Tok k; k.s = w; k.size = 20; k.align = 'c'; k.i = true; out.push_back(k); }
			Tok br; br.t = Tok::Brk; out.push_back(br);
		}
		auto text = [&](const std::string& s) {
			std::size_t a = 0; bool first = true;
			while (true) {
				const auto nl = s.find('\n', a);
				const std::string line = s.substr(a, nl == std::string::npos ? std::string::npos : nl - a);
				if (!first) { para(); if (st.align != 'j' && !st.pEl) st.align = 'j'; }
				for (auto& w : words(line, '\0')) push(w);
				first = false;
				if (nl == std::string::npos) break;
				a = nl + 1;
			}
		};
		static const std::regex tag(
			R"(<\/?(b|i|u)>|<p\s+align\s*=\s*['"]?(center|left|right)['"]?\s*>|<\/p>|<font\s+size\s*=\s*['"]?(\d+)['"]?\s*>|<\/font>|<br\s*\/?>|\[pagebreak\])",
			std::regex::ECMAScript | std::regex::icase);
		std::size_t last = 0;
		for (auto it = std::sregex_iterator(t.begin(), t.end(), tag); it != std::sregex_iterator(); ++it) {
			const auto& m = *it;
			text(t.substr(last, m.position() - last));
			last = m.position() + m.length();
			std::string g = m.str();
			for (auto& c : g) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
			if (m[1].matched) {
				const char k = static_cast<char>(std::tolower(static_cast<unsigned char>(m.str(1)[0])));
				const bool on = g[1] != '/';
				(k == 'b' ? st.b : k == 'i' ? st.i : st.u) = on;
			} else if (m[2].matched) {
				const char a = static_cast<char>(std::tolower(static_cast<unsigned char>(m.str(2)[0])));
				st.align = a == 'c' ? 'c' : a == 'l' ? 'l' : 'r'; st.pEl = true; para();
			} else if (g == "</p>") { st.align = 'j'; st.pEl = false; }
			else if (m[3].matched) st.size = std::stoi(m.str(3));
			else if (g == "</font>") st.size = 20;
			else if (g.rfind("<br", 0) == 0) para();
			else { Tok k; k.t = Tok::Brk; out.push_back(k); }
		}
		text(t.substr(last));
		return out;
	}

	float Layout(const std::vector<Tok>& tok, int a, int b, const Fonts& f, std::vector<Placed>* out)
	{
		// a <p> opens on its first word, a para token closes it (an empty one gets a <br>), repeated para tokens add
		// nothing, each <p> ends with a .55em margin; words wrap at the box width, a line is as tall as its tallest
		// word; justify spreads every line but a paragraph's last
		const float W = kPageW - 2 * kPadX;
		float h = 0;
		struct W8 { int tok; float w, px, lh; };
		std::vector<W8> line;
		float lineW = 0, spW = 0;
		char  align = 'j';
		bool  open = false, words = false;
		auto width = [&](const Tok& x, float px, float* sp) {
			ImFont* font = x.i && f.italic ? f.italic : f.regular;
			const std::string word = x.s + " ";
			const float ipx = px * g_em;
			float w = font ? font->CalcTextSizeA(ipx, FLT_MAX, 0, word.c_str()).x : word.size() * px * .45f;
			if (x.b) w *= 1.06f;   // synthesised bold is a little wider
			*sp = font ? font->CalcTextSizeA(ipx, FLT_MAX, 0, " ").x : px * .25f;
			return w;
		};
		auto flush = [&](bool last) {
			if (line.empty()) return;
			float lh = 0;
			for (auto& w : line) lh = std::max(lh, w.lh);
			if (out) {
				const float used = lineW - spW, extra = W - used;
				float x = align == 'c' ? extra / 2 : align == 'r' ? extra : 0;
				const float gap = align == 'j' && !last && line.size() > 1 ? extra / (line.size() - 1) : 0;
				for (auto& w : line) { out->push_back({ w.tok, x, h, w.px, lh }); x += w.w + gap; }
			}
			h += lh; line.clear(); lineW = 0;
		};
		auto close = [&] {
			if (!open) return;
			if (!line.empty()) flush(true); else if (!words) h += LineOf(20);
			h += kFontPx * .55f;
			open = false;
		};
		for (int k = a; k < b; ++k) {
			const auto& x = tok[k];
			if (x.t == Tok::Para) { close(); continue; }
			if (x.t != Tok::Word) continue;
			if (!open) { open = true; words = false; align = x.align; }
			if (x.sp) { h += 150; continue; }
			const float px = PxOf(x.size);
			float       sp = 0;
			const float w = width(x, px, &sp);
			if (!line.empty() && lineW + w - sp > W) flush(false);
			line.push_back({ k, w, px, LineOf(x.size) });
			lineW += w; spW = sp;
			words = true;
		}
		close();
		return h;
	}

	namespace
	{
		float Height(const std::vector<Tok>& tok, int a, int b, const Fonts& f) { return Layout(tok, a, b, f, nullptr); }
	}

	std::vector<Page> Paginate(const std::vector<Tok>& tok, const Fonts& f)
	{
		const float H = kPageH - kPadT - kPadB;
		std::vector<Page> pages;
		int s = 0; const int n = static_cast<int>(tok.size());
		while (s < n) {
			while (s < n && (tok[s].t == Tok::Para || tok[s].t == Tok::Brk)) ++s;
			if (s >= n) break;
			int lim = s; while (lim < n && tok[lim].t != Tok::Brk) ++lim;
			int lo = s + 1, hi = lim, best = s + 1;
			auto fits = [&](int e) { return Height(tok, s, e, f) <= H; };
			if (fits(hi)) best = hi;
			else while (lo <= hi) { const int m = (lo + hi) >> 1; if (fits(m)) { best = m; lo = m + 1; } else hi = m - 1; }
			pages.push_back({ s, best });
			s = best;
		}
		if (pages.empty()) pages.push_back({ 0, 0 });
		return pages;
	}

	int PagesOf(const std::string& title, const std::string& author, const std::string& text, const Fonts& f)
	{
		static std::unordered_map<std::string, int> cache;   // the preview keys on title|length too
		const std::string key = title + "|" + std::to_string(text.size()) + "|" + std::to_string(std::hash<std::string>{}(text));
		if (auto it = cache.find(key); it != cache.end()) return it->second;
		const auto tok = Tokenize(text, &title, &author);
		const int  n = static_cast<int>(Paginate(tok, f).size());
		cache[key] = n;
		return n;
	}
}
