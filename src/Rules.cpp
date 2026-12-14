#include "Rules.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <fstream>
#include <map>
#include <mutex>
#include <regex>
#include <set>
#include <unordered_map>
#include <vector>

namespace hq::rules
{
	int LevelOf(int xp)
	{
		int l = 0;
		for (int i = 0; i < static_cast<int>(kLevelXp.size()); ++i)
			if (xp >= kLevelXp[i]) l = i;
		return l;
	}

	std::size_t VisibleLength(std::string_view text)
	{
		// same pattern as the preview's TAG
		static const std::regex tag(
			R"(<\/?(b|i|u)>|<p\s+align\s*=\s*['"]?(center|left|right)['"]?\s*>|<\/p>|<font\s+size\s*=\s*['"]?(\d+)['"]?\s*>|<\/font>|<br\s*\/?>|\[pagebreak\])",
			std::regex::ECMAScript | std::regex::icase);
		std::size_t removed = 0;
		const std::string s(text);
		for (auto it = std::sregex_iterator(s.begin(), s.end(), tag); it != std::sregex_iterator(); ++it)
			removed += static_cast<std::size_t>(it->length());
		return s.size() - removed;
	}

	std::string VisibleText(std::string_view text)
	{
		static const std::regex tag(
			R"(<\/?(b|i|u)>|<p\s+align\s*=\s*['"]?(center|left|right)['"]?\s*>|<\/p>|<font\s+size\s*=\s*['"]?(\d+)['"]?\s*>|<\/font>|<br\s*\/?>|\[pagebreak\])",
			std::regex::ECMAScript | std::regex::icase);
		return std::regex_replace(std::string(text), tag, "");
	}

	SaleResult Sell(std::size_t visibleChars, Grade g, int copies, int& xp, TitleSales& t)
	{
		SaleResult r{ 0, 0 };
		const int level = LevelOf(xp);   // the preview prices the whole sale at the level it started at
		for (int k = 0; k < copies; ++k) {
			r.gold += JsRound(static_cast<double>(BookValue(visibleChars, level, g)) * .5 * SaleFactor(t.week, level));
			r.xp += t.ever ? 1 : 5;
			++t.ever;
			++t.week;
		}
		xp += r.xp;
		return r;
	}

	namespace
	{
		std::vector<std::uint64_t> g_words;   // sorted hashes of the words (lower case)
		std::atomic<bool>          g_wordsReady{ false };
		std::once_flag             g_wordsOnce;
		std::uint64_t Hash(std::string_view w)
		{
			std::uint64_t h = 1469598103934665603ull;
			for (unsigned char c : w) { h ^= c; h *= 1099511628211ull; }
			return h;
		}
		bool IsWord(std::string_view w) { return std::binary_search(g_words.begin(), g_words.end(), Hash(w)); }

		// UTF-8, a character at a time (a broken one: U+FFFD)
		char32_t Utf8Next(std::string_view s, std::size_t& i)
		{
			const unsigned char c = static_cast<unsigned char>(s[i]);
			if (c < 0x80) { ++i; return c; }
			const int n = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
			if (!n || i + n >= s.size()) { ++i; return 0xFFFD; }   // (not a lead byte, or cut off)
			char32_t cp = c & (0x3F >> n);
			for (int k = 1; k <= n; ++k) {
				const unsigned char x = static_cast<unsigned char>(s[i + k]);
				if ((x & 0xC0) != 0x80) { i += k; return 0xFFFD; }
				cp = (cp << 6) | (x & 0x3F);
			}
			i += n + 1;
			return cp;
		}
		void AppendUtf8(std::string& o, char32_t c)
		{
			if (c < 0x80) o += static_cast<char>(c);
			else if (c < 0x800) { o += static_cast<char>(0xC0 | (c >> 6)); o += static_cast<char>(0x80 | (c & 0x3F)); }
			else if (c < 0x10000) { o += static_cast<char>(0xE0 | (c >> 12)); o += static_cast<char>(0x80 | ((c >> 6) & 0x3F)); o += static_cast<char>(0x80 | (c & 0x3F)); }
			else { o += static_cast<char>(0xF0 | (c >> 18)); o += static_cast<char>(0x80 | ((c >> 12) & 0x3F)); o += static_cast<char>(0x80 | ((c >> 6) & 0x3F)); o += static_cast<char>(0x80 | (c & 0x3F)); }
		}
		bool IsCJK(char32_t c)
		{
			return (c >= 0x3040 && c <= 0x30FF) || (c >= 0x3400 && c <= 0x4DBF) || (c >= 0x4E00 && c <= 0x9FFF) || (c >= 0xAC00 && c <= 0xD7AF) ||
			       (c >= 0xF900 && c <= 0xFAFF) || (c >= 0x20000 && c <= 0x2FA1F) || (c >= 0x1100 && c <= 0x11FF) || (c >= 0x3130 && c <= 0x318F);
		}
		// letters of the alphabets with upper and lower case: Latin (with its accented letters), Greek, Cyrillic
		bool IsLetter(char32_t c)
		{
			return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= 0xC0 && c <= 0x24F && c != 0xD7 && c != 0xF7) ||
			       (c >= 0x370 && c <= 0x3FF && c != 0x37E && c != 0x387) || (c >= 0x400 && c <= 0x52F);
		}
		char32_t Lower(char32_t c)
		{
			if (c >= 'A' && c <= 'Z') return c + 32;
			if (c >= 0xC0 && c <= 0xDE && c != 0xD7) return c + 32;
			if (c >= 0x100 && c <= 0x17F && !(c & 1) && c != 0x130 && c != 0x138) return c + 1;   // (Latin Extended-A's pairs; near enough)
			if (c >= 0x391 && c <= 0x3AB && c != 0x3A2) return c + 32;                            // Greek
			if (c >= 0x410 && c <= 0x42F) return c + 32;                                          // Cyrillic А-Я
			if (c >= 0x400 && c <= 0x40F) return c + 80;                                          // Ѐ-Џ
			if (c >= 0x460 && c <= 0x52F && !(c & 1)) return c + 1;                               // (the rest of Cyrillic's pairs)
			return c;
		}
		std::mutex                              g_craftMtx;
		std::unordered_map<std::uint64_t, double> g_craft;
	}

	void LoadWords()
	{
		std::call_once(g_wordsOnce, [] {
			std::vector<std::uint64_t> v;
			v.reserve(380000);
			for (const char* f : { "Data\\SKSE\\Plugins\\Hearthquill\\words.txt", "Data\\SKSE\\Plugins\\Hearthquill\\lore.txt" }) {
				std::ifstream in(f);
				std::string   w;
				while (std::getline(in, w)) {
					while (!w.empty() && (w.back() == '\r' || w.back() == ' ')) w.pop_back();
					for (auto& c : w) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
					if (!w.empty()) v.push_back(Hash(w));
				}
			}
			std::sort(v.begin(), v.end());
			v.erase(std::unique(v.begin(), v.end()), v.end());
			g_words = std::move(v);
			g_wordsReady = !g_words.empty();
		});
	}
	bool WordsReady() { return g_wordsReady; }

	namespace { std::atomic<bool> g_judging{ true }; }
	void SetJudging(bool on) { g_judging = on; }
	bool Judging() { return g_judging; }

	double Craft(std::string_view text)
	{
		if (!g_judging) return 1.0;
		if (!g_wordsReady) return 1.0;   // (not loaded yet: no judgement)
		const std::uint64_t key = Hash(text);
		{ std::lock_guard lk(g_craftMtx); if (auto it = g_craft.find(key); it != g_craft.end()) return it->second; }
		// the words, lower case (letters and apostrophes; an apostrophe's tail dropped: "dragon's" is "dragon"). Letters of
		// any language: Latin, Greek, Cyrillic (Russian, Ukrainian...) make words as English does; a Chinese, Japanese or
		// Korean character is a word of its own
		std::vector<std::string> words;
		std::vector<std::string> sentences;
		std::string w, sent;
		auto endWord = [&] {
			if (const auto q = w.find('\''); q != std::string::npos) w.resize(q);
			if (!w.empty()) { words.push_back(w); sent += w; sent += ' '; }
			w.clear();
		};
		for (std::size_t i = 0; i < text.size();) {
			std::size_t at = i;
			const char32_t c = Utf8Next(text, i);
			if (IsCJK(c)) { endWord(); w.assign(text.substr(at, i - at)); endWord(); continue; }
			if (c == '\'' || c == 0x2019) { w += '\''; continue; }
			if (IsLetter(c)) { AppendUtf8(w, Lower(c)); continue; }
			endWord();
			if (c == '.' || c == '!' || c == '?' || c == '\n' || c == 0x3002 || c == 0xFF01 || c == 0xFF1F) { if (!sent.empty()) sentences.push_back(sent); sent.clear(); }
		}
		endWord();
		if (!sent.empty()) sentences.push_back(sent);
		double craft = 0;
		if (!words.empty()) {
			// real words: of those three letters or more, the share in the dictionary or Tamriel's names (85% or more is
			// full marks - names and the odd coinage are fine; half or less is nothing)
			// (only words in the Latin alphabet are looked up: there's no dictionary here for other languages, so their
			// words count as real; gibberish in them is still caught by the variety and the repeats below)
			int longN = 0, real = 0;
			for (auto& x : words) {
				const bool latin = std::all_of(x.begin(), x.end(), [](char ch) { return static_cast<unsigned char>(ch) < 0x80; });
				if (!latin) { ++longN; ++real; continue; }
				if (x.size() >= 3) { ++longN; if (IsWord(x)) ++real; }
			}
			const double realFrac = longN ? static_cast<double>(real) / longN : 0;
			const double wordScore = std::clamp((realFrac - .5) / .35, 0.0, 1.0);
			// variety: the share of different words in each run of 50 (prose runs .6-.8; one word repeated, near 0)
			const std::size_t win = std::min<std::size_t>(50, words.size());
			double mattr = 0; int nw = 0;
			for (std::size_t i = 0; i + win <= words.size(); i += std::max<std::size_t>(1, win / 2)) {
				std::set<std::string> u(words.begin() + i, words.begin() + i + win);
				mattr += static_cast<double>(u.size()) / win; ++nw;
			}
			mattr = nw ? mattr / nw : 0;
			const double variety = words.size() < 12 ? 1.0 : std::clamp((mattr - .25) / .3, 0.0, 1.0);
			// a sentence pasted in again and again: the words in repeats of a sentence of four words or more don't count
			std::map<std::string, int> seen; std::size_t dupWords = 0;
			for (auto& snt : sentences) {
				const auto n = static_cast<std::size_t>(std::count(snt.begin(), snt.end(), ' '));
				if (n >= 4 && seen[snt]++ > 0) dupWords += n;
			}
			const double dup = 1 - std::min(1.0, static_cast<double>(dupWords) / words.size());
			craft = wordScore * variety * dup;
		}
		std::lock_guard lk(g_craftMtx);
		if (g_craft.size() > 512) g_craft.clear();
		return g_craft[key] = craft;
	}

	// a text's length in characters, not bytes (a Russian letter is two bytes, a Chinese one three); a Chinese, Japanese
	// or Korean character counts as two, carrying about what two of ours do
	double CharCount(std::string_view t)
	{
		double n = 0;
		for (std::size_t i = 0; i < t.size();) { const char32_t c = Utf8Next(t, i); n += IsCJK(c) ? 2 : 1; }
		return n;
	}

	double EffortChars(std::string_view visibleText, const Effort& e)
	{
		const double len = CharCount(visibleText);
		if (!g_judging) return len;   // (not judged: every character counts)
		double base = e.typed < 0 ? len * .6 : std::min(e.typed, e.secs * 5) + .5 * e.pasted;
		base = std::min(base, len);
		return base * Craft(visibleText);
	}
}
