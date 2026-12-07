#pragma once
// Per save (SKSE co-save). The in-game menu is the preview page, and the page's own state object is kept here exactly as
// the page saves it (`page`): drafts, library, printed stock, sales, reputation. What the page changes in it that is real
// in the game (gold, vanilla materials, a bought press, a newly bound book) is applied by Sync.cpp.
#include "Rules.h"

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace hq
{
	struct LibBook   // one entry of the page's state.lib
	{
		std::string   title, author, text;
		std::uint8_t  cover = 0, dye = 0;
		std::int16_t  slotFine = -1, slotSmudged = -1;   // pool slots of its Fine and Smudged copies (its own: the Good ones)
		rules::Effort eff;                               // what went into writing it (Rules.h)
		double        effChars = 0;                      // its characters by that effort: what it's priced and read by
	};

	struct State
	{
		std::string               page;          // the page's `state`, as JSON
		std::vector<std::int16_t> slots;         // pool slot (0..249) of state.lib[i]
		bool                      pressOwned = false;
		RE::FormID                pressRef = 0;
		float                     weekStart = 0;  // GameDaysPassed when the market week began

		// derived, not saved
		std::vector<LibBook>       lib;           // state.lib, parsed
		std::int32_t               xp = 0;
		std::map<std::string, int> sold;          // state.sold: copies sold this market week, by title
		std::uint32_t              gen = 1;       // bumped when a save loads: the page boots again
		int                        pageGold = 0;  // what the page was last told it has
		std::map<std::string, int> pageInv;

		void Clear();
		void Parse();                             // lib, xp from page
		std::vector<std::int16_t> retired;       // slots of deleted books: never given out again (copies may still be in the world)
		int  FreeSlot() const;
	};

	State& GetState();
}
