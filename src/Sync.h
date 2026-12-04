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
}
