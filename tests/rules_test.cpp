// Prints the C++ rules on a fixed grid of inputs; rules_test.py compares against the preview's JavaScript.
#include "../src/Rules.h"
#include <cstdio>
using namespace hq::rules;
int main()
{
	const char* texts[] = { "Plain text.", "<p align='center'><font size='40'>Title</font></p><br>Body <b>bold</b> <i>it</i>[pagebreak]x",
		"<P ALIGN=\"left\">mixed <U>case</U></p><br/>", "no <tags> here <b >x" };
	for (auto t : texts) std::printf("vis %zu\n", VisibleLength(t));
	for (int xp : { 0, 9, 10, 59, 100, 699, 700, 5000 }) std::printf("lvl %d\n", LevelOf(xp));
	for (std::size_t v : { 500u, 1234u, 40000u })
		for (int l = 0; l < 10; ++l)
			for (Grade g : { Grade::Fine, Grade::Good, Grade::Smudged }) std::printf("val %lld\n", BookValue(v, l, g));
	for (int l : { 0, 4, 9 })
		for (int s = 0; s < 14; ++s) std::printf("sf %.6f\n", SaleFactor(s, l));
	for (int p : { 1, 7, 33 })
		for (int n : { 1, 4, 10, 11, 25 }) { auto d = NeedsFor(p, n); std::printf("need %d %d %d %d %d\n", d.paper, d.ink, d.charcoal, d.strips, d.leather); }
	for (int xp0 : { 0, 25, 690 }) for (int n : { 1, 6, 15 }) {
		int xp = xp0; TitleSales t{ 2, 2 }; TitleSales t0{};
		auto r = Sell(2345, Grade::Fine, n, xp, xp0 == 25 ? t0 : t);
		std::printf("sell %lld %d %d\n", r.gold, r.xp, xp);
	}
	for (double a : { 49.9, 50.0, 79.99, 80.0 }) std::printf("grade %s\n", GradeName(GradeOf(a)));
}
