#pragma once
// Letters past A-Z on the printing press's type (Chinese, Japanese, Korean, accented Latin, Cyrillic, Greek...): drawn
// from a font on the player's Windows (Microsoft YaHei, Yu Gothic, Malgun Gothic, Segoe UI...), the first that has the
// letter, and kept. The press's own 5 x 7 capitals stay for A-Z.
#include <cstdint>
#include <vector>

namespace hq::typeface
{
	struct Bitmap { int w = 0, h = 0; std::vector<std::uint8_t> a; };   // coverage 0-255, the letter filling its box
	const Bitmap* Get(char32_t cp);                                       // nullptr: no font has it
	bool IsCJK(char32_t cp);                                              // a letter that stands alone (no spaces between)
	char32_t Upper(char32_t cp);
	bool     IsLetter(char32_t cp);
}
