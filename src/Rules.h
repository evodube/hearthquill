#pragma once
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
	inline constexpr std::array<const char*, 10> kLevelName{ "Unknown Scribbler", "Hopeful Writer", "Local Writer",
		"Published Author", "Known Author", "Respected Author", "Renowned Author", "Celebrated Author", "Famous Author",
		"Master of the Written Word" };
	inline constexpr std::array<double, 10> kRepM{ 1, 1.2, 1.4, 1.6, 1.8, 2, 2.25, 2.5, 2.75, 3 };

	enum class Grade : std::uint8_t { Fine, Good, Smudged };
	inline constexpr double GradeMult(Grade g) { return g == Grade::Fine ? 1.1 : g == Grade::Smudged ? .85 : 1.0; }
	inline constexpr const char* GradeName(Grade g) { return g == Grade::Fine ? "Fine" : g == Grade::Smudged ? "Smudged" : "Good"; }
	// average of the four print steps (0-100 each): Fine at 80+, Smudged under 50
	inline Grade GradeOf(double avg) { return avg >= 80 ? Grade::Fine : avg >= 50 ? Grade::Good : Grade::Smudged; }

	// JS Math.round (halves round up, toward +infinity)
	inline long long JsRound(double x) { return static_cast<long long>(std::floor(x + .5)); }

	int LevelOf(int xp);

	// Skyrim book markup removed: <b> <i> <u>, <p align=..>, </p>, <font size=..>, </font>, <br>, [pagebreak]
	std::size_t VisibleLength(std::string_view text);

	// price = round((10 + 0.6 * sqrt(visibleChars)) * REPM[level] * GRADE)
	inline long long BookValue(std::size_t visibleChars, int level, Grade g)
	{
		return JsRound((10 + .6 * std::sqrt(static_cast<double>(visibleChars))) * kRepM[level] * GradeMult(g));
	}

	// each title sells 3 + level copies a week at full price, then -20% per extra copy, down to 30%
	inline int    WeekLimit(int level) { return 3 + level; }
	inline double SaleFactor(int soldThisWeek, int level)
	{
		const int L = WeekLimit(level);
		return soldThisWeek < L ? 1.0 : std::max(.3, 1 - .2 * (soldThisWeek - L + 1));
	}

	// materials for a run of n copies of a book with `pages` pages (vanilla items, Skyrim.esm)
	struct Needs { int paper, ink, charcoal, strips, leather; };
	inline Needs NeedsFor(int pages, int n)
	{
		const int pg = pages * n;
		auto ceilDiv = [](int a, int b) { return (a + b - 1) / b; };
		return { ceilDiv(pg, 50), ceilDiv(pg, 100), 1, ceilDiv(n, 4), ceilDiv(n, 10) };
	}
	struct Item { const char* key; const char* name; int value; std::uint32_t formID; };
	inline constexpr std::array<Item, 5> kItems{ {
		{ "paper", "Roll of Paper", 4, 0x033761 },
		{ "ink", "Inkwell", 1, 0x04C3C6 },
		{ "charcoal", "Charcoal", 2, 0x033760 },
		{ "strips", "Leather Strips", 3, 0x0800E4 },
		{ "leather", "Leather", 10, 0x0DB5D2 },   // also the hides the covers are cut from in binding
	} };

	// selling k copies one at a time, as the preview's sell(): merchants pay half, first sale of a title +5 rep, later +1
	struct SaleResult { long long gold; int xp; };
	struct TitleSales { int week = 0; int ever = 0; };
	SaleResult Sell(std::size_t visibleChars, Grade g, int copies, int& xp, TitleSales& t);
}
