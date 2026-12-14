#pragma once
// Translations. Every piece of text a player reads goes through T() (or F() for one with numbers or names in it), keyed
// by its English. Data\SKSE\Plugins\Hearthquill\Translations\Hearthquill_<language>.po (gettext; <language> is the
// game's sLanguage, e.g. english, french, german, russian) maps each English text to its translation; anything it
// doesn't cover stays English. Hearthquill_english.po lists every text there is (tools/gen_po.py writes it).
#include <functional>

namespace hq::tr
{
	void        Load();                  // kDataLoaded: the game's language's file, if there is one
	const char* T(const char* en);       // the translation, or en
	std::string F(const char* enFmt, ...);   // printf on the translated format (keep its %s / %d in the same order)
	const std::string& Language();
	std::size_t        Count();      // texts the loaded file translates
	std::string        AllJson();
	void               EachText(const std::function<void(const std::string&)>& f);   // every translated text (the fonts' letters)    // every translation, {English: translated} (for the Magelight page)
}
using hq::tr::T;
using hq::tr::F;
#ifndef N_
#define N_(s) s
#endif
//   // a text to translate, kept English where it's written (in a table): T() it where it's shown
