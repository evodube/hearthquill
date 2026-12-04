#pragma once
// Skyrim book markup -> words -> pages, as the preview does it (tokenize / build / paginate in preview/index.html).
// The page box is the preview's: 340 x 470 with 38/34/44 padding, IM Fell English 15px, line height 1.42, paragraphs
// 0.55em apart; other sizes are size*0.75 px at line height 1.15. Widths come from the menu's own font (ImGui), so a
// page break can land a word or two away from the browser's.
#include <string>
#include <vector>

struct ImFont;

namespace hq::book
{
	struct Tok
	{
		enum Kind : std::uint8_t { Word, Para, Brk } t = Word;
		std::string s;
		bool  b = false, i = false, u = false, sp = false;
		int   size = 20;
		char  align = 'j';   // j justify, l, c, r
	};

	std::vector<Tok> Tokenize(const std::string& text, const std::string* title = nullptr, const std::string* author = nullptr);

	struct Fonts { ImFont* regular = nullptr; ImFont* italic = nullptr; };

	// one word placed on a page: x, y (top of its line) in CSS px inside the content box, at CSS px size `px`
	struct Placed { int tok; float x, y, px, lineH; };
	// lays out tokens [a,b) in the page's content box as build() + the page CSS do; returns the content height
	float Layout(const std::vector<Tok>& tok, int a, int b, const Fonts& f, std::vector<Placed>* out);
	using Page = std::pair<int, int>;   // [first token, end)
	std::vector<Page> Paginate(const std::vector<Tok>& tok, const Fonts& f);

	// CSS sizes a font by its em square, ImGui by ascent - descent: this is (ascent - descent) / unitsPerEm from the TTF,
	// so CSS px * EmFactor = the ImGui size that draws the same width. Set once from the book font (overlay, tests).
	float EmFactorOf(const char* ttfPath);
	void  SetEm(float factor);
	float Em();

	int PagesOf(const std::string& title, const std::string& author, const std::string& text, const Fonts& f);  // cached

	inline constexpr float kPageW = 340, kPageH = 470, kPadT = 38, kPadX = 34, kPadB = 44, kFontPx = 15, kLine = 1.42f;
	inline float PxOf(int size) { return size == 20 ? kFontPx : size * .75f; }   // CSS px (multiply by Em() for ImGui)
	inline float LineOf(int size) { return size == 20 ? kFontPx * kLine : size * .75f * 1.15f; }
}
