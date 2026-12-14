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
		// the words, lower case (letters and apostrophes; an apostrophe's tail dropped: "dragon's" is "dragon")
		std::vector<std::string> words;
		std::vector<std::string> sentences;
		std::string w, sent;
		auto endWord = [&] {
			if (const auto q = w.find('\''); q != std::string::npos) w.resize(q);
			if (!w.empty()) { words.push_back(w); sent += w; sent += ' '; }
			w.clear();
		};
		for (char ch : text) {
			const unsigned char c = static_cast<unsigned char>(ch);
			if (std::isalpha(c) || c == '\'') { w += static_cast<char>(std::tolower(c)); continue; }
			endWord();
			if (c == '.' || c == '!' || c == '?' || c == '\n') { if (!sent.empty()) sentences.push_back(sent); sent.clear(); }
		}
		endWord();
		if (!sent.empty()) sentences.push_back(sent);
		double craft = 0;
		if (!words.empty()) {
			// real words: of those three letters or more, the share in the dictionary or Tamriel's names (85% or more is
			// full marks - names and the odd coinage are fine; half or less is nothing)
			int longN = 0, real = 0;
			for (auto& x : words) if (x.size() >= 3) { ++longN; if (IsWord(x)) ++real; }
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

	double EffortChars(std::string_view visibleText, const Effort& e)
	{
		const double len = static_cast<double>(visibleText.size());
		if (!g_judging) return len;   // (not judged: every character counts)
		double base = e.typed < 0 ? len * .6 : std::min(e.typed, e.secs * 5) + .5 * e.pasted;
		base = std::min(base, len);
		return base * Craft(visibleText);
	}
}
