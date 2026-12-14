#pragma once
#ifndef N_
#define N_(s) s   // a text to translate (src/Tr.h)
#endif
// Hearthquill rules: a line-for-line port of the preview (preview/index.html), so the game prices,
// grades and sells exactly as the preview does. tests/rules_test checks this file against the preview's
// own JavaScript; keep the two in step.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>

namespace hq::rules
{
	inline constexpr int         kPoolSize = 250;      // bound books (BOOK forms in Hearthquill.esp)
	inline constexpr std::size_t kMaxChars = 40000;    // longest vanilla book
	inline constexpr std::size_t kMinChars = 500;      // visible characters needed to bind
	inline constexpr int         kPressCost = 1000;    // gold

	// reputation: [threshold, title]; REPM is the price multiplier per level
	inline constexpr std::array<int, 10>         kLevelXp{ 0, 10, 30, 60, 100, 160, 240, 350, 500, 700 };
	inline constexpr std::array<const char*, 10> kLevelName{ N_("Unknown Scribbler"), N_("Hopeful Writer"), N_("Local Writer"),
		N_("Published Author"), N_("Known Author"), N_("Respected Author"), N_("Renowned Author"), N_("Celebrated Author"), N_("Famous Author"),
		N_("Master of the Written Word") };
	inline constexpr std::array<double, 10> kRepM{ 1, 1.2, 1.4, 1.6, 1.8, 2, 2.25, 2.5, 2.75, 3 };

	enum class Grade : std::uint8_t { Fine, Good, Smudged };
	inline constexpr double GradeMult(Grade g) { return g == Grade::Fine ? 1.1 : g == Grade::Smudged ? .85 : 1.0; }
	inline constexpr const char* GradeName(Grade g) { return g == Grade::Fine ? N_("Fine") : g == Grade::Smudged ? N_("Smudged") : N_("Good"); }
	// average of the four print steps (0-100 each): Fine at 80+, Smudged under 50
	inline Grade GradeOf(double avg) { return avg >= 85 ? Grade::Fine : avg >= 50 ? Grade::Good : Grade::Smudged; }
	constexpr double kFineFloor = 70;   // and for Fine, no step under this: one good step can't carry a sloppy one

	// JS Math.round (halves round up, toward +infinity)
	inline long long JsRound(double x) { return static_cast<long long>(std::floor(x + .5)); }

	int LevelOf(int xp);

	// Skyrim book markup removed: <b> <i> <u>, <p align=..>, </p>, <font size=..>, </font>, <br>, [pagebreak]
	std::size_t VisibleLength(std::string_view text);
	std::string VisibleText(std::string_view text);   // the same, the text itself

	// price = round((10 + 0.6 * sqrt(visibleChars)) * REPM[level] * GRADE)
	inline long long BookValue(std::size_t visibleChars, int level, Grade g)
	{
		return JsRound((10 + .6 * std::sqrt(static_cast<double>(visibleChars))) * kRepM[level] * GradeMult(g));
	}

	// ---- how much a book is worth its length: the effort behind it, not just its size
	// What was written into it: characters typed (at most 5 a second of active writing - no macro), pasted ones at half,
	// none of it more than the book's own length. A book from before this was kept (typed < 0) counts 60% of its length.
	struct Effort { double typed = -1, pasted = 0, secs = 0; };
	// Whether it reads as writing (0..1): real words (an English dictionary and Tamriel's own names - not keyboard mash),
	// some variety in them (not one word over and over), and no sentence pasted in again and again
	// Settings' "Judge the writing" (Hearthquill.ini bJudgeWriting, on by default): off, a book counts as written in full -
	// pasted text, time spent and gibberish no longer matter (craft is Fine, every character counts)
	void   SetJudging(bool on);
	bool   Judging();
	double Craft(std::string_view visibleText);
	void   LoadWords();     // the word lists (SKSE\Plugins\Hearthquill\words.txt, lore.txt); in the background, once
	bool   WordsReady();
	// the characters a book is priced and read by: its effort, as writing (Craft)
	double CharCount(std::string_view text);   // characters, not bytes (Chinese, Japanese, Korean ones count two)
	double EffortChars(std::string_view visibleText, const Effort& e);
	inline constexpr double kTitleRep = 25;   // the most reputation one title can bring: write new books, not 100 copies of one
	inline const char* CraftName(double c) { return c >= .8 ? N_("Fine") : c >= .5 ? N_("Fair") : c >= .2 ? N_("Thin") : N_("Gibberish"); }
	// reputation a reader brings, by the book's effort and the copy's grade: about 2 for a solid 2,500-character story
	inline double Renown(double effortChars, Grade g)
	{
		const double r = std::min(4.0, std::sqrt(std::max(0.0, effortChars)) / 25.0);
		return r * (g == Grade::Fine ? 1.25 : g == Grade::Smudged ? .3 : 1.0);
	}

	// Speech XP when a copy is read: as much as selling it (the game's own barter XP is the gold), x1 at the first
	// level up to x2 at the top
	inline double ReadSpeechXp(int level, double copyValue) { return copyValue * (1.0 + level / 9.0); }
	// each title sells 3 + level copies a week at full price, then -20% per extra copy, down to 30%
	inline int    WeekLimit(int level) { return 3 + level; }
	inline double SaleFactor(int soldThisWeek, int level)
	{
		const int L = WeekLimit(level);
		return soldThisWeek < L ? 1.0 : std::max(.3, 1 - .2 * (soldThisWeek - L + 1));
	}

	// materials for a run of n copies: one of each per copy (vanilla items, Skyrim.esm)
	struct Needs { int paper, ink, charcoal, strips, leather; };
	inline Needs NeedsFor(int /*pages*/, int n) { return { n, n, n, n, n }; }
	struct Item { const char* key; const char* name; int value; std::uint32_t formID; };
	inline constexpr std::array<Item, 5> kItems{ {
		{ "paper", N_("Roll of Paper"), 4, 0x033761 },
		{ "ink", N_("Inkwell"), 1, 0x04C3C6 },
		{ "charcoal", N_("Charcoal"), 2, 0x033760 },
		{ "strips", N_("Leather Strips"), 3, 0x0800E4 },
		{ "leather", N_("Leather"), 10, 0x0DB5D2 },   // also the hides the covers are cut from in binding
	} };

	// selling k copies one at a time, as the preview's sell(): merchants pay half, first sale of a title +5 rep, later +1
	struct SaleResult { long long gold; int xp; };
	struct TitleSales { int week = 0; int ever = 0; };
	SaleResult Sell(std::size_t visibleChars, Grade g, int copies, int& xp, TitleSales& t);
}
