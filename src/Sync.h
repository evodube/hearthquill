#pragma once
// The page is the preview, unchanged: it keeps its own `state` and saves it after every action. Sync turns those saves
// into the real game: gold and vanilla materials (Rules.h kItems) change by what the page changed, a bought press is set
// down in the world, a newly bound book gets a pool form and the bound original goes to the player.
#include <string>

namespace hq::sync
{
	std::string ForPage();                    // the save's state for hqBoot, with real gold, materials, press and market week
	std::string Refresh();                    // the same parts only, for hqRefresh when the menu opens again
	void        FromPage(std::string_view json);
	// printed copies to the player's pack, as real books: the Good ones the book's own form, Fine and Smudged a form each
	// (given one the first time), named and valued by grade. Game thread.
	void        GiveCopies(int libIndex, const char* grade, int n);
	void        InstallSales();               // copies sold to merchants: counted for the market week, shelved a day
	void        CheckReaders();               // copies a day on a merchant's shelf: bought and read - reputation. Game thread
	// Judge the writing switched: every book's worth and readers worked out again (game thread)
	void Rejudge(bool on);
}
