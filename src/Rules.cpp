#include "Rules.h"

#include <algorithm>
#include <regex>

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
}
