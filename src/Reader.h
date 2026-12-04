#pragma once
// The preview's book view (Book(stage, pager) in preview/index.html), natively: the two-page spread of a book's pages
// as Book.cpp lays them out, the page turn in two halves (the old page folds up to the spine, the new one unfolds from
// it; the spine never moves), the pager (‹ Pages 2–3 of 10 ›) and the Page [  ] box that jumps to a page.
#include "Book.h"

namespace hq::reader
{
	struct View
	{
		std::vector<book::Tok>  tok;
		std::vector<book::Page> pages;
		int    i = 0;              // left page of the spread
		int    to = -1;            // turning to (left page), -1 when still
		float  t = 0;              // 0..1 through the turn
		char   jump[4] = {};
		std::size_t key = 0;       // what was laid out (title + author + text)
	};

	// lay the book out again if its text changed (cheap when it hasn't)
	void Set(View& v, const std::string& title, const std::string& author, const std::string& text, const book::Fonts& f);
	// the spread, scaled to the width given, with the pager under it
	void Draw(View& v, float width, const book::Fonts& f, bool keys);
}
