#include "Print.h"
#include "WebMenu.h"
#include "Audio.h"

#include "BookPool.h"
#include "lab/Grind.h"
#include "Menu.h"
#include "Overlay.h"
#include "lab/Overlay.h"
#include "Rules.h"
#include "lab/Scene.h"
#include "State.h"
#include "TypeFace.h"
#include "Sync.h"

#define IMGUI_DEFINE_MATH_OPERATORS
#include <imgui.h>
#include <nlohmann/json.hpp>

namespace hq::print
{
	using V = hb::Vec3;
	using Q = hb::Quat;
	namespace
	{
		std::vector<float> g_pasteH;                  // the paste brushed on, a height per cover pixel (see PasteStamp)
		double g_lastPX = 1e9, g_lastPZ = 1e9;        // the brush's last point (a stroke is stamped between)
		// ---------------------------------------------------------------- the preview's numbers
		constexpr double BEDX = 86.9, BEDTOP = 57.8, TX = -87, TZ = 14, Y0 = 54.2, RR = 2.3, RL = 22, PI = 3.14159265358979;
		constexpr double OX = 21.75, OZ = 13.5, SP = 2;
		const V PIV_CARRIAGE{ 86.9, 0, 55.7 }, PIV_TYMPAN{ 123.8, 0, 57.5 }, PIV_FRISKET{ 168, 0, 101.5 };
		const V PIV_SCREW{ 0, 0, 114.957 }, PIV_LEVER{ 0, 0, 102.572 }, PIV_PLATEN{ -.58, .112, 76.46 };
		double DEG(double d) { return d * PI / 180; }
		// three.js (y up) -> the scene (z up)
		V L(double x, double y, double z) { return { x, -z, y }; }
		Q RotX(double a) { return Q::FromAxisAngle({ 1, 0, 0 }, a); }
		Q RotY3(double a) { return Q::FromAxisAngle({ 0, 0, 1 }, a); }      // three's y axis is the scene's z
		Q RotZ3(double a) { return Q::FromAxisAngle({ 0, -1, 0 }, a); }     // three's z axis is the scene's -y
		Q RotYL(double a) { return Q::FromAxisAngle({ 0, 1, 0 }, a); }      // the press's own y (Blender / Skyrim)
		Q RotZL(double a) { return Q::FromAxisAngle({ 0, 0, 1 }, a); }

		// ---------------------------------------------------------------- input from the overlay (render thread)
		std::mutex g_inMtx;
		struct In { float x = 0, y = 0; bool down = false; } g_in;
		std::atomic<bool> g_doneClicked{ false };

		// what the HUD shows (written on the main thread, read on the render thread)
		std::mutex g_hudMtx;
		// the interface as Hearthenchant and Hearthedging draw theirs: the step and its meter up top, the hint and the
		// four steps' scores along the bottom, the keys bottom right, the result card at the end
		struct Hud
		{
			std::string title, hint, label, sheet; int labelKind = 0; bool showDone = false; int step = 0; std::string bindPhase;
			bool meter = false; float n = 0, z0 = 0, z1 = 0; bool redEnd = false;   // the track: value, the good band, the end
			double scores[4]{}; int done = 0;
			bool mark = false; V markAt{};                                   // the next hole: a pencil cross on the paper
			bool thread = false, tail = false; V eye{}, anchor{};            // the string, from the needle's eye
			bool glue = false; std::vector<char> paste;                      // the paste brushed on so far
			bool result = false; std::string resTitle, resGrade, resLine; double resAvg = 0; int resGradeIdx = 1;
		} g_hud;
		std::atomic<bool> g_confirm{ false }, g_finishClicked{ false };
		void Meter(float n, float z0 = 0, float z1 = 0, bool redEnd = false) { std::lock_guard lk(g_hudMtx); g_hud.meter = true; g_hud.n = n; g_hud.z0 = z0; g_hud.z1 = z1; g_hud.redEnd = redEnd; }
		void NoMeter() { std::lock_guard lk(g_hudMtx); g_hud.meter = false; }

		// ---------------------------------------------------------------- the run
		struct Prop { Scene::Id id = -1; };
		std::atomic<bool> g_running{ false };
		int    g_book = 0, g_copies = 1, g_pages = 1;
		std::vector<double> g_scores;
		int    g_step = 0;
		double g_t = 0;
		std::vector<std::pair<double, std::function<void()>>> g_timers;
		void After(double s, std::function<void()> f) { g_timers.push_back({ g_t + s, std::move(f) }); }

		struct Tween { double* v; double from, to, t0, dur; std::function<void()> then; };
		std::vector<Tween> g_tweens;
		void TweenTo(double& v, double to, double dur, std::function<void()> then = nullptr) { g_tweens.push_back({ &v, v, to, g_t, dur, std::move(then) }); }

		// press state (the preview's press.*)
		double bedTarget = 0, carX = 0, tympanA = 0, frisketA = 0, pullP = 0, drumA = 0;
		double sheetX = 0, sheetY = 0, sheetLift = 0, flipA = 0; bool sheetShown = false, sheetPrinted = false;
		Scene::Id idFrame, idScrew, idLever, idPlaten, idCarriage, idTympan, idFrisket, idForme, idSheet, idSheetP, idFloor;
		Scene::Id idRoller, idDrum, idAwl, idNeedle, idBrush, idShears, idShearsB, idBlock, idHide, idBack, idSpine, idFront, idBackP, idSpineP, idFrontP, idBook;
		Scene::Id idMark[5], idHole[5], idSew[6];

		void Label(std::string s, int kind = 0) { std::lock_guard lk(g_hudMtx); g_hud.label = std::move(s); g_hud.labelKind = kind; }
		void View(const char* n)
		{
			static const std::map<std::string, std::pair<V, V>> views{
				{ "idle", { L(150, 190, -320), L(-40, 72, 0) } }, { "ink", { L(BEDX, 118, -60), L(BEDX, BEDTOP, 3) } },
				{ "paper", { L(100, 152, -60), L(150, 82, 0) } }, { "pull", { L(115, 128, -150), L(8, 82, 0) } },
				{ "bind", { L(TX + 12, Y0 + 44, TZ - 52), L(TX + 11, Y0 + 2, TZ - 14) } }, { "cut", { L(TX + 12, Y0 + 66, TZ - 50), L(TX + 12, Y0, TZ - 12) } },
				{ "cover", { L(TX + 12, Y0 + 72, TZ - 54), L(TX + 12, Y0, TZ - 1) } } };
			// the preview's views, stood back a third further and a little wider, so the press and bench sit in the frame
			const auto& v = views.at(n);
			Scene::SetEye(v.second + (v.first - v.second) * 1.35, v.second, 44.0f);
		}

		// the mouse onto a level plane at three.js height y (the preview's hitY): false if it misses
		bool HitY(double y, double& x, double& z)
		{
			In in; { std::lock_guard lk(g_inMtx); in = g_in; }
			double lx, ly;
			if (!Scene::Unproject(in.x, in.y, y, lx, ly)) return false;
			x = lx; z = -ly;
			return true;
		}

		// ---------------------------------------------------------------- the forme's ink (the preview's canvas, 512 x 352)
		// The forme is raised type (art/build.py's Forme: a block per cell, TYPEH high), each with a letter on its face;
		// the roller inks the letters, and a pull prints them, the right way round, on the sheet's underside.
		constexpr int    COLS = 22, ROWS = 11;
		constexpr double TYPEH = .5;   // (the blocks' height in art/build.py)
		float cov[COLS * ROWS]{};
		int   lens[ROWS];
		char32_t glyph[COLS * ROWS]{};   // (any letter: A-Z in the press's own capitals, others from a font - see TypeFace)
		bool  InCell(int c, int r) { return c < lens[r]; }
		ID3D11ShaderResourceView* g_formeTex = nullptr;
		ID3D11ShaderResourceView* g_printTex = nullptr;
		std::deque<std::pair<int, ID3D11ShaderResourceView*>> g_oldTex;   // let go a few frames later (frames in flight)
		double g_formeDrawn = -1;

		// 5 x 7 capitals, a row a byte, bit 4 the left column
		constexpr std::uint8_t kFont[26][7] = {
			{ 14, 17, 17, 31, 17, 17, 17 }, { 30, 17, 17, 30, 17, 17, 30 }, { 14, 17, 16, 16, 16, 17, 14 }, { 30, 17, 17, 17, 17, 17, 30 },
			{ 31, 16, 16, 30, 16, 16, 31 }, { 31, 16, 16, 30, 16, 16, 16 }, { 14, 17, 16, 23, 17, 17, 15 }, { 17, 17, 17, 31, 17, 17, 17 },
			{ 14, 4, 4, 4, 4, 4, 14 }, { 7, 2, 2, 2, 2, 18, 12 }, { 17, 18, 20, 24, 20, 18, 17 }, { 16, 16, 16, 16, 16, 16, 31 },
			{ 17, 27, 21, 21, 17, 17, 17 }, { 17, 17, 25, 21, 19, 17, 17 }, { 14, 17, 17, 17, 17, 17, 14 }, { 30, 17, 17, 30, 16, 16, 16 },
			{ 14, 17, 17, 17, 21, 18, 13 }, { 30, 17, 17, 30, 20, 18, 17 }, { 15, 16, 16, 14, 1, 1, 30 }, { 31, 4, 4, 4, 4, 4, 4 },
			{ 17, 17, 17, 17, 17, 17, 14 }, { 17, 17, 17, 17, 17, 10, 4 }, { 17, 17, 17, 21, 21, 21, 10 }, { 17, 17, 10, 4, 10, 17, 17 },
			{ 17, 17, 10, 4, 4, 4, 4 }, { 31, 1, 2, 4, 8, 16, 31 } };
		void PickGlyphs()
		{
			// random letters, weighted toward the common ones so a line looks like words
			static const char* kLetters = "EEEEEEETTTTTAAAAOOOOIIIINNNNSSSHHHRRRDDLLCCUMMWFGYPBVK";
			std::mt19937 rng{ std::random_device{}() };
			for (char32_t& g : glyph) g = static_cast<char32_t>(kLetters[rng() % std::strlen(kLetters)]);
		}

		// the book set in type: its title and text as words of capitals (the type has no others: marks and figures are
		// left out), laid line by line into the forme's lines, word-wrapped; each sheet sets the next stretch of it (the
		// book's pages as they'd come off the press), round to the start when it runs out. Letters past A-Z are set too
		// (accented, Cyrillic, Greek, Chinese, Japanese, Korean: TypeFace draws them), and Chinese, Japanese and Korean
		// letters stand each as a word of its own, with no space after (their lines break between any two)
		struct Word { std::u32string s; bool join = false; };
		std::vector<Word> g_words;
		char32_t NextCp(const std::string& s, std::size_t& i)
		{
			const auto u = [&](std::size_t k) { return static_cast<unsigned char>(s[k]); };
			const unsigned char c = u(i);
			if (c < 0x80) { ++i; return c; }
			int n = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
			if (!n || i + n >= s.size()) { ++i; return 0xFFFD; }
			char32_t cp = c & (0x3F >> n);
			for (int k = 1; k <= n; ++k) { if (i + k >= s.size() || (u(i + k) & 0xC0) != 0x80) { i += k; return 0xFFFD; } cp = (cp << 6) | (u(i + k) & 0x3F); }
			i += n + 1;
			return cp;
		}
		void ReadWords(const std::string& title, const std::string& text)
		{
			g_words.clear();
			auto add = [](const std::string& src) {
				std::u32string w; bool tag = false, ent = false;
				auto flush = [&] { if (!w.empty()) { g_words.push_back({ w }); w.clear(); } };
				for (std::size_t i = 0; i < src.size();) {
					const char32_t ch = NextCp(src, i);
					if (ch == '<') { tag = true; flush(); continue; }   // (markup in the text: skipped)
					if (tag) { if (ch == '>') tag = false; continue; }
					if (ent) { if (ch == ';' || ch == ' ') ent = false; continue; }   // (&amp; and the like: skipped)
					if (ch == '&') { ent = true; flush(); continue; }
					if (ch >= 'a' && ch <= 'z') w += (char32_t)(ch - 32);
					else if (ch >= 'A' && ch <= 'Z') w += ch;
					else if (ch == '\'' || ch == 0x2019) continue;   // (don't -> DONT)
					else if (typeface::IsCJK(ch)) { flush(); g_words.push_back({ std::u32string(1, ch), true }); }
					else if (ch >= 0xC0 && ch != 0xFFFD && typeface::IsLetter(ch)) w += typeface::Upper(ch);
					else flush();
				}
				flush();
			};
			add(title); add(text);
		}
		bool SetGlyphs(int sheet)
		{
			if (g_words.empty()) return false;
			std::size_t wi = 0, ci = 0;   // the word, and how far into it (a word longer than a line runs on)
			for (int sh = 0; sh <= sheet; ++sh)
				for (int r = 0; r < ROWS; ++r) {
					int c = 0;
					while (c < lens[r]) {
						if (wi >= g_words.size()) { wi = 0; ci = 0; }
						const auto& w = g_words[wi];
						const int left = (int)(w.s.size() - ci), room = lens[r] - c;
						if (left > room && ci == 0 && (int)w.s.size() <= lens[r] && c > 0) break;   // to the next line
						const int n = std::min(left, room);
						for (int k = 0; k < n; ++k, ++c) if (sh == sheet) glyph[r * COLS + c] = w.s[ci + k];
						ci += n;
						if (ci >= w.s.size()) {
							++wi; ci = 0;
							// a space after a word, not after a Chinese, Japanese or Korean letter followed by another
							const bool join = w.join && wi < g_words.size() && g_words[wi].join;
							if (!join && c < lens[r]) { if (sh == sheet) glyph[r * COLS + c] = ' '; ++c; }
						}
					}
					if (sh == sheet) for (; c < COLS; ++c) glyph[r * COLS + c] = ' ';
				}
			return true;
		}
		void SetType(int sheet) { if (!SetGlyphs(sheet)) PickGlyphs(); }

		// a pixel canvas. The camera sees both textures turned half round (u and v reversed), so: the forme is cell c, r at
		// u = c, v = ROWS - 1 - r, its letters flipped in v - on screen mirror writing, as type is, its lines from the
		// right; the sheet has cell c at u = COLS - 1 - c, its letters flipped in u and v - on screen it reads true
		struct Canvas
		{
			int W, H; std::vector<std::uint8_t> px;
			Canvas(int w, int h) : W(w), H(h), px(w * h * 4) {}
			void Rect(float x0, float y0, float w, float h, int r, int g, int b, float a)
			{
				for (int y = std::max(0, (int)y0); y < std::min(H, (int)(y0 + h)); ++y)
					for (int x = std::max(0, (int)x0); x < std::min(W, (int)(x0 + w)); ++x) {
						auto* p = &px[(y * W + x) * 4];
						p[0] = (std::uint8_t)(p[0] * (1 - a) + r * a); p[1] = (std::uint8_t)(p[1] * (1 - a) + g * a); p[2] = (std::uint8_t)(p[2] * (1 - a) + b * a); p[3] = 255;
					}
			}
			// a letter in the box x0,y0 w,h; flipU / flipV mirror it in the texture
			void Glyph(char32_t ch, float x0, float y0, float w, float h, bool flipU, bool flipV, int r, int g, int b, float a)
			{
				if (ch > 'Z' || (ch < 'A' && ch > ' ')) { FontGlyph(ch, x0, y0, w, h, flipU, flipV, r, g, b, a); return; }
				if (ch < 'A' || ch > 'Z') return;
				const float dw = w / 5, dh = h / 7;
				for (int j = 0; j < 7; ++j)
					for (int i = 0; i < 5; ++i)
						if (kFont[ch - 'A'][j] & (16 >> i)) {
							const int ii = flipU ? 4 - i : i, jj = flipV ? 6 - j : j;
							Rect(x0 + ii * dw, y0 + jj * dh, std::ceil(dw), std::ceil(dh), r, g, b, a);
						}
			}
			// a letter past A-Z, from a font (TypeFace): fitted in the box keeping its shape, each pixel by its coverage
			void FontGlyph(char32_t ch, float x0, float y0, float w, float h, bool flipU, bool flipV, int r, int g, int b, float a)
			{
				const auto* bm = typeface::Get(ch);
				if (!bm) return;
				const bool  wide = typeface::IsCJK(ch);
				const float bx = wide ? x0 - w * .12f : x0, bw = wide ? w * 1.24f : w;   // (a square letter: the sort's full width)
				const float sc = std::min(bw / bm->w, h / bm->h), dw = bm->w * sc, dh = bm->h * sc;
				const float ox = bx + (bw - dw) / 2, oy = y0 + (h - dh) / 2;
				for (int y = std::max(0, (int)oy); y < std::min(H, (int)std::ceil(oy + dh)); ++y)
					for (int x = std::max(0, (int)ox); x < std::min(W, (int)std::ceil(ox + dw)); ++x) {
						float u = (x + .5f - ox) / dw, v = (y + .5f - oy) / dh;
						if (u < 0 || u >= 1 || v < 0 || v >= 1) continue;
						if (flipU) u = 1 - u;
						if (flipV) v = 1 - v;
						const int   sx = std::min(bm->w - 1, (int)(u * bm->w)), sy = std::min(bm->h - 1, (int)(v * bm->h));
						const float k = a * bm->a[sy * bm->w + sx] / 255.f;
						if (k <= 0) continue;
						auto* p = &px[(y * W + x) * 4];
						p[0] = (std::uint8_t)(p[0] * (1 - k) + r * k); p[1] = (std::uint8_t)(p[1] * (1 - k) + g * k); p[2] = (std::uint8_t)(p[2] * (1 - k) + b * k); p[3] = 255;
					}
			}
		};

		void DrawForme(bool clean)
		{
			constexpr int S = 2, W = 512 * S, H = 352 * S;   // (twice the preview's canvas: the letters crisp)
			Canvas cv(W, H);
			cv.Rect(0, 0, W, H, 0x57, 0x52, 0x4b, 1);   // the chase and furniture, below type height
			cv.Rect(0, 0, 6 * S, 6 * S, 92, 88, 82, 1);   // the sorts' sides (art/build.py's Forme maps them here)
			const float cw = (float)W / COLS, rh = (float)H / ROWS;
			for (int r = 0; r < ROWS; ++r)
				for (int c = 0; c < COLS; ++c) {
					if (!InCell(c, r)) continue;
					const float k = clean ? 0 : cov[r * COLS + c];
					const float x0 = c * cw + 3 * S, y0 = (ROWS - 1 - r) * rh + 7 * S, w = cw - 6 * S, h = rh - 14 * S;
					const float gx = x0 + w * .14f, gy = y0 + h * .1f, gw = w * .72f, gh = h * .8f;
					const char32_t ch = glyph[r * COLS + c];
					// the sort's shoulder, dull and below the face: the roller never touches it
					cv.Rect(x0, y0, w, h, 88, 84, 78, 1);
					// the letter stands up from it: lit on one side, its shadow on the other (as the camera sees it, light
					// from the upper left), then its face, bright lead, black as it's inked. Reversed, as type is (the camera
					// sees the texture upside down: flipped in v as well, it stands upright)
					cv.Glyph(ch, gx + 1.5f * S, gy - 1.5f * S, gw, gh, false, true, 30, 27, 24, .8f);
					cv.Glyph(ch, gx - .8f * S, gy + .8f * S, gw, gh, false, true, 214, 206, 192, .7f);
					// three plain shades, by what the ink score counts (ScoreInk): none, some (not enough yet), inked
					const bool inked = k >= .8f, some = k >= .05f;
					const int  lr = inked ? 14 : some ? 92 : 172, lg = inked ? 12 : some ? 86 : 164, lb = inked ? 10 : some ? 78 : 150;
					cv.Glyph(ch, gx, gy, gw, gh, false, true, lr, lg, lb, 1);
					// heavy (short of a blot): the ink stands wet on it, a glint - enough, stop rolling here
					if (k > 2.f && k <= 2.6f) cv.Glyph(ch, gx - .5f * S, gy + .5f * S, gw * .9f, gh * .9f, false, true, 120, 128, 140, .45f);
					if (k > 2.6f) cv.Glyph(ch, gx - .6f * S, gy - .6f * S, gw * 1.06f, gh * 1.06f, false, true, 6, 4, 3, .9f);   // over-inked: it spreads
				}
			if (auto* srv = Render3D::MakeTexture(W, H, cv.px)) {
				if (g_formeTex) g_oldTex.push_back({ 4, g_formeTex });
				g_formeTex = srv;
				Scene::LookOf(idForme).skin = srv;
			}
		}

		// the pulled sheet: the letters the ink was on, printed as dark as they were inked (blotted where over-inked).
		// The sheet is turned over about its long edge to show it, so the print is the forme flipped across v; drawn here
		// as the camera sees it, the text reads the right way
		void DrawPrinted()
		{
			constexpr int S = 2, W = 512 * S, H = 352 * S;
			Canvas cv(W, H);
			std::mt19937 rng{ 7 };
			for (int y = 0; y < H; y += 2)
				for (int x = 0; x < W; x += 2) {   // parchment, a little mottled
					const int n = (int)(rng() % 9) - 4;
					cv.Rect((float)x, (float)y, 2, 2, 150 + n, 144 + n, 133 + n, 1);
				}
			const float cw = (float)W / COLS, rh = (float)H / ROWS;
			for (int r = 0; r < ROWS; ++r)
				for (int c = 0; c < COLS; ++c) {
					if (!InCell(c, r)) continue;
					const float k = cov[r * COLS + c], v = std::min(1.f, k);
					if (v < .03f) continue;
					const float x0 = (COLS - 1 - c) * cw + 3 * S, y0 = (ROWS - 1 - r) * rh + 7 * S, w = cw - 6 * S, h = rh - 14 * S;
					cv.Glyph(glyph[r * COLS + c], x0 + w * .14f, y0 + h * .1f, w * .72f, h * .8f, true, true, 22, 18, 16, .25f + .7f * v);
					if (k > 2.6f) cv.Rect(x0 + w * .05f, y0 + h * .05f, w * .9f, h * .9f, 16, 12, 10, .55f);   // a blot
				}
			if (auto* srv = Render3D::MakeTexture(W, H, cv.px)) {
				if (g_printTex) g_oldTex.push_back({ 4, g_printTex });
				g_printTex = srv;
				Scene::LookOf(idSheetP).skin = srv;
			}
		}

		// ---------------------------------------------------------------- placing the press and pieces each frame
		void PlacePress(double dt)
		{
			carX += (bedTarget - carX) * std::min(1.0, dt * 3.2);   // stepBed: the carriage eases to where it's sent
			const V car = PIV_CARRIAGE + V{ carX, 0, 0 };
			const Q qT = RotYL(tympanA), qF = qT * RotYL(frisketA);
			const V tym = car + (PIV_TYMPAN - PIV_CARRIAGE);
			const V fri = tym + qT.Rotate(PIV_FRISKET - PIV_TYMPAN);
			Scene::Place(idFrame, { 0, 0, 0 }, {});
			// the bar turns the screw, and the screw, its hose and the platen hung from it go down together: the tube and the
			// cords stay joined to the platen all the way (the platen alone used to drop, leaving them short of it)
			const double ang = pullP * DEG(27);
			const V drop{ 0, 0, std::min(1.0, pullP / .66) * 6.9 + std::max(0.0, pullP - .66) * 1.2 };
			Scene::Place(idScrew, PIV_SCREW - drop, RotZL(ang));
			Scene::Place(idLever, PIV_LEVER - drop, RotZL(ang));
			Scene::Place(idPlaten, PIV_PLATEN - drop, {});
			Scene::Place(idCarriage, car, {});
			Scene::Place(idTympan, tym, qT);
			Scene::Place(idFrisket, fri, qF);
			Scene::Place(idForme, car + V{ 0, 0, BEDTOP + .15 - 55.7 }, {});
			// printed, the ink is on the underside (it lay on the type): the sheet is turned over to show it, about its
			// long edge, the blank back going over until it stands on edge, then the printed face coming down
			const V sp = car + V{ sheetX, sheetY, BEDTOP + .15 - 55.7 + TYPEH + .12 + sheetLift + std::sin(flipA) * 15 };
			const bool face = sheetPrinted && flipA >= PI / 2;
			Scene::Place(face ? idSheetP : idSheet, sp, RotX(face ? flipA - PI : flipA));
			Scene::Hide(idSheet, !sheetShown || face);
			Scene::Hide(idSheetP, !sheetShown || !face);
		}

		void NextStep(double score);
		// a run of n copies prints n sheets: each is laid and pulled (the type inked once); their scores are averaged
		int g_sheet = 0; double g_paperSum = 0, g_pullSum = 0;
		void StartStep(int i);

		// ================================================================ 1. ink the type (P3.ink)
		struct Ink { bool drag = false; double dx = 0, dz = 0, moved = 0; bool done = false; double rx = BEDX, rz = -24, ry = BEDTOP + .15 + .5 + RR + 5; } ink;
		double FormeX() { return BEDX + carX; }
		// the roller turns as a brayer in the hand does: its handle stays on the near side (it never swings round to the
		// far side - at most ~80 degrees either way), it rolls back and forth along a stroke without turning, and it eases
		// round to a stroke's new line, read from the stroke itself (the last few units of it), not each twitch of the mouse.
		// It rolls as far as it goes and inks the band under its length
		double rollA = 0, rollDX = 0, rollDZ = 0;
		void Roll(double ax, double az, double bx, double bz)
		{
			const double fx0 = FormeX(), mx = bx - ax, mz = bz - az, L = std::hypot(mx, mz), HL = RL / 2;
			if (L < 1e-4) return;
			{
				// the stroke's line: recent movement, either way along it counting the same (a back-and-forth stroke is one
				// line), the older fading as the roller goes
				const double keep = std::exp(-L / 4.0);
				const double sx = mx * rollDX + mz * rollDZ < 0 ? -mx : mx, sz = mx * rollDX + mz * rollDZ < 0 ? -mz : mz;
				rollDX = rollDX * keep + sx; rollDZ = rollDZ * keep + sz;
				if (std::hypot(rollDX, rollDZ) > 1.5) {
					double want = std::atan2(rollDX, rollDZ);
					// the same line the other way round, whichever is nearer where it is now (no flip)...
					while (want - rollA > PI / 2) want -= PI;
					while (want - rollA < -PI / 2) want += PI;
					// ...and the handle kept on the near side
					want = std::clamp(want, -1.4, 1.4);
					rollA += (want - rollA) * std::min(1.0, L * .12);
				}
			}
			const double axX = std::cos(rollA), axZ = -std::sin(rollA);   // the axle
			const double dvX = std::sin(rollA), dvZ = std::cos(rollA);    // the way it rolls
			const int    steps = std::max(1, (int)std::ceil(L / .2));
			for (int k = 0; k < steps; ++k) {
				const double x = ax + mx * (k + .5) / steps, z = az + mz * (k + .5) / steps, d = L / steps;
				for (int r = 0; r < ROWS; ++r) {
					const double czp = 15 - (r + .5) * 30 / ROWS;   // (the first line the far one: art/build.py's Forme)
					for (int c = 0; c < COLS; ++c) {
						if (!InCell(c, r)) continue;
						const double cxp = fx0 - 22 + (c + .5) * 44 / COLS, rx = cxp - x, rz = czp - z;   // (cell c at u = c: art/build.py's Forme)
						if (std::abs(rx * dvX + rz * dvZ) <= .6 && std::abs(rx * axX + rz * axZ) < HL) cov[r * COLS + c] += (float)(d * .283);
					}
				}
			}
			drumA += (mx * dvX + mz * dvZ) / RR;
		}
		struct InkScore { double even; int heavy; double score; int wet; };
		InkScore ScoreInk()
		{
			int n = 0, g = 0, b = 0, h = 0;
			for (int r = 0; r < ROWS; ++r) for (int c = 0; c < COLS; ++c) {
				if (!InCell(c, r)) continue;
				++n; const float v = cov[r * COLS + c];
				if (v > 2.6f) ++b; else if (v >= .8f) { ++g; if (v > 2.f) ++h; }   // (heavy, short of a blot: three-quarter marks)
			}
			return { (double)g / n, b, 100.0 * (g - .25 * h) / n - b * 3, h };
		}
		void InkStart()
		{
			View("ink"); bedTarget = 0; sheetShown = false;
			for (int r = 0; r < ROWS; ++r) lens[r] = r == 0 ? 12 : r % 4 == 3 ? 13 + ((r * 7) % 6) : COLS;
			std::fill(std::begin(cov), std::end(cov), 0.f);
			SetType(0);
			ink = {}; rollA = 0; rollDX = rollDZ = 0;
			Scene::Hide(idRoller, false); Scene::Hide(idDrum, false);
			DrawForme(false);
			std::lock_guard lk(g_hudMtx); g_hud.showDone = true;
		}
		void InkDone()
		{
			Audio::SetLoop("loop_roller", 0.f);
			if (ink.done) return;
			ink.done = true;
			{ std::lock_guard lk(g_hudMtx); g_hud.showDone = false; }
			Scene::Hide(idRoller, true); Scene::Hide(idDrum, true);
			const auto s = ScoreInk();
			Label(s.heavy ? hq::tr::F("%d over-inked", s.heavy) : s.even > .85 ? std::string(T("Evenly inked")) : std::string(T("Patchy ink")), s.score >= 75 ? 1 : 2);
			After(.9, [] { Label(""); });
			NextStep(s.score);
		}
		void InkFrame(double dt, bool down, bool pressed, bool released)
		{
			const auto s = ScoreInk();
			char b[96]; std::snprintf(b, sizeof b, T("Even coverage %d%%%s"), (int)std::round(s.even * 100), (s.heavy ? " \xC2\xB7 " + hq::tr::F("%d over-inked", s.heavy) : s.wet ? " \xC2\xB7 " + hq::tr::F("%d heavy (wet)", s.wet) : std::string()).c_str());
			Label(b, s.heavy ? 2 : 0);
			Meter((float)s.even, .85f, 1.f);
			double hx, hz;
			const bool hit = HitY(BEDTOP + .15 + TYPEH, hx, hz);
			const double YR = BEDTOP + .15 + TYPEH + RR;
			if (hit) {
				hz = std::clamp(hz, -19.0, 19.0);
				if (pressed) { ink.drag = true; ink.dx = hx; ink.dz = hz; }
				if (ink.drag && down) { ink.moved += std::hypot(hx - ink.dx, hz - ink.dz); Roll(ink.dx, ink.dz, hx, hz); ink.dx = hx; ink.dz = hz; if (g_t - g_formeDrawn > .08) { DrawForme(false); g_formeDrawn = g_t; } }
				ink.rx = hx; ink.rz = hz; ink.ry = ink.drag ? YR : YR + 5;
			}
			if (released) { ink.drag = false; DrawForme(false); }
			{   // the roller's sound is its rolling: played as fast as it turns (a scrub), silent the moment it stops
				static double s_v = 0;
				const double sp = dt > 0 ? ink.moved / dt : 0; ink.moved = 0;
				const double want = ink.drag && down ? std::min(1.4, sp / 40.0) : 0.0;
				s_v += (want - s_v) * std::min(1.0, dt * (want > s_v ? 25 : 18));
				if (s_v < .03) Audio::SetLoop("loop_roller", 0.f);
				else Audio::SetLoop("loop_roller", static_cast<float>(std::min(1.0, std::sqrt(s_v))) * .9f, static_cast<float>(.45 + .6 * s_v));
			}
			Scene::Place(idRoller, L(ink.rx, ink.ry, ink.rz), RotY3(rollA));
			Scene::Place(idDrum, L(ink.rx, ink.ry, ink.rz), RotY3(rollA) * RotX(drumA));
		}

		// ================================================================ 2. lay the paper (P3.paper)
		struct Paper { bool drag = false, placed = false; double hx = 0, hz = 0, x0 = 0, y0 = 0; } paper;
		void PaperStart()
		{
			View("ink"); bedTarget = 0; Label(T("Drag the sheet onto the inked type")); NoMeter();
			sheetShown = true; sheetPrinted = false; flipA = 0; sheetX = 0; sheetY = -34; sheetLift = 6; paper = {};
			if (g_sheet > 0) { SetType(g_sheet); DrawForme(false); }   // the next stretch of the book set for this sheet (the ink stays as rolled)
		}
		void PaperFrame(double dt, bool down, bool pressed, bool released)
		{
			if (!paper.drag) sheetLift = paper.placed ? std::max(0.0, sheetLift - dt * 30) : std::max(2.0, sheetLift - dt * 20);
			double hx, hz;
			if (pressed && !paper.placed && HitY(BEDTOP + 2, hx, hz)) { paper.drag = true; paper.hx = hx; paper.hz = hz; paper.x0 = sheetX; paper.y0 = sheetY; sheetLift = 2.5; Audio::Take("paper_", .55f); }
			if (paper.drag && down && HitY(BEDTOP + 2, hx, hz)) { sheetX = paper.x0 + (hx - paper.hx); sheetY = paper.y0 - (hz - paper.hz); }
			if (released && paper.drag) {
				paper.drag = false;
				const double d = std::hypot(sheetX, sheetY);
				if (d > 3.5) { Label(T("Line it up over the type")); Audio::Take("paper_", .3f, .1f); return; }
				sheetX = sheetY = 0; paper.placed = true; Label(T("Laid square on the type"), 1);
				Audio::Take("paper_", .45f, .1f);
				// frisket and tympan fold down over the sheet, then the rounce runs the carriage in under the platen
				After(.6, [d] {
					Label(""); View("pull");
					Audio::Play({ "creak_0", .35f, 1.25f });   // the frisket and tympan's hinges
					TweenTo(frisketA, DEG(-134), .7, [d] { Audio::Play({ "latch_0", .45f, 1.1f }); TweenTo(tympanA, DEG(-136), .9, [d] { Audio::Play({ "latch_0", .5f, .9f }); bedTarget = -BEDX; Audio::Play({ "carriage_0", .6f, 1.f }); After(1.4, [d] { g_paperSum += std::max(0.0, 100 - d * 8); StartStep(2); }); }); });
				});
			}
		}

		// ================================================================ 3. pull the press (P3.pull): two pulls
		struct Pull { bool drag = false, ready = false; float startX = 0; double want = 0; int pull = 0; double doneV = -1; std::vector<double> scores; } pl;
		void PullStart()
		{
			View("pull"); Label(T("First pull")); pl = {}; pullP = 0;
			After(.5, [] { pl.ready = true; });
			Meter(0, .68f, .78f, true);
		}
		void PullRelease()
		{
			if (pl.doneV >= 0) return;
			pl.drag = false;
			if (pullP > .08) { const int n = std::max(1, Audio::Count("creak_")); Audio::Play({ "creak_" + std::to_string(static_cast<int>(Audio::Now() * 7) % n), .55f, .82f }); }   // the bar swinging back
			const double lo = .68, hi = .78, mid = (lo + hi) / 2, hw = (hi - lo) / 2, d = std::abs(pullP - mid);
			// the press never fails: hauled to the end the bar just stops, a heavy impression; too light a faint one
			pl.doneV = d <= hw ? 100 - d / hw * 30 : std::max(25.0, 70 - (d - hw) * 420);
			pl.scores.push_back(pl.doneV);
			Label(pl.doneV >= 75 ? T("A clean impression") : pullP > hi ? T("Too hard: a heavy impression") : T("Too light: a faint impression"), pl.doneV < 50 ? 2 : 1);
			After(.9, [] {
				if (pl.pull == 0) { pl.pull = 1; pl.doneV = -1; pl.ready = false; Label(T("Second pull")); After(.5, [] { pl.ready = true; }); return; }
				NoMeter();
				double avg = 0; for (double s : pl.scores) avg += s; avg /= pl.scores.size();
				Label(""); bedTarget = 0; View("ink"); Audio::Play({ "carriage_1", .55f, 1.f });
				// the tympan and frisket come up, the sheet is lifted off the type and turned over to show the print
				After(1.1, [avg] { TweenTo(tympanA, 0, .9, [avg] { TweenTo(frisketA, 0, .7, [avg] {
					sheetPrinted = true; DrawPrinted(); Label(T("Turned over: the printed page"));
				Audio::Take("paper_", .7f, .08f);
					TweenTo(flipA, PI, 1.1, [avg] { After(1.2, [avg] {
						Label(""); g_pullSum += avg;
						if (++g_sheet < g_copies) { sheetShown = false; StartStep(1); return; }   // the next sheet
						g_scores.push_back(g_paperSum / g_copies); NextStep(g_pullSum / g_copies);
					}); });
				}); }); });
			});
		}
		void PullFrame(double dt, float mx, bool down, bool pressed, bool released)
		{
			float sw, sh; Overlay::ScreenSize(sw, sh);
			if (pressed && pl.doneV < 0 && pl.ready) { pl.drag = true; pl.startX = mx; pl.want = pullP; Audio::Take("creak_", .8f, .1f); }   // the screw takes the strain
			if (pl.drag && down) pl.want = std::clamp((mx - pl.startX) / (sw * .45), 0.0, 1.0);
			{
				const double before = pullP;
				if (pl.drag && pl.doneV < 0) pullP = std::min(1.0, pullP + (pl.want - pullP) * std::min(1.0, dt * 14));   // the bar stops at its end
				else if (pullP > 0) pullP = std::max(0.0, pullP - dt * (pl.doneV < 0 ? .8 : 1.4));
				// the platen meets the paper (a deep, slow book-slam until a proper thump is recorded), and the frame strains on
				if (before < .62 && pullP >= .62) { Audio::Take("press_", .9f, .04f); }
				if (before < .9 && pullP >= .9) Audio::Take("creak_", .7f, .05f);
			}
			if (released && pl.drag) { if (pullP > .08) PullRelease(); pl.drag = false; }
			if (pl.doneV < 0 || pl.pull == 0) Meter((float)pullP, .68f, .78f, true);
		}

		// ================================================================ 4. bind the book (P3.bind)
		struct Bind
		{
			std::string phase = "punch";
			int next = 0, si = 0;
			double holes[5][2];         // x, z
			double hitT = -9, awX = 0, awZ = 0; bool pushing = false; float pushY = 0; double depth = 0;
			std::vector<std::pair<double, double>> per; std::vector<char> cut;   // the scored line's points, cut or not
			std::vector<double> perS; double lastS = -1;   // each point's distance round the line; where the shears last were on it
			std::vector<std::pair<double, double>> trail;
			double devSum = 0, devN = 0; int cutScore = 0; bool drag = false;
			bool sewing = false, sewShown = false, sewPulled = false; int sewHole = 0; double sewT = 0, ndX = 0, ndY = 0, ndZ = 0; Q ndQ{};
			double shX = 0, shZ = 0, shA = 0, shWant = 0, biteT = -9, snipP = 0, shOpen = -.12; int shSign = 1;
			std::vector<char> glue; double brX = 0, brZ = 0;
			double bkX = 0, bkY = 0, bkZ = 0, dragDx = 0, dragDz = 0, homeX = 0, homeY = 0, homeZ = 0;
			double fold = 0, foldBase = 0, foldDragX = 0, pT = 0; bool coverShown = false, sent = false, coverClean = false;
		} bd;
		const double HX = TX + 12, HZ = TZ - 14;   // the hide and the cover rig
		double TOP() { return Y0 + 3.42; }
		void ShowMark()
		{
			for (int k = 0; k < 5; ++k) Scene::Hide(idMark[k], true);   // (the old gold discs: the HUD pencils a cross instead)
		}
		void PlaceBlock()   // the block and everything on it ride together (the preview attaches the string to it)
		{
			const V at = L(bd.bkX, bd.bkY, bd.bkZ);
			for (Scene::Id id : { idBlock }) Scene::Place(id, at, {});
			for (int k = 0; k < 5; ++k) { Scene::Place(idMark[k], at, {}); Scene::Place(idHole[k], at, {}); }
			for (int k = 2; k <= 5; ++k) Scene::Place(idSew[k], at, {});
		}
		// a point of the line's distance round it (from the far left corner, along the far edge, down the right, back along
		// the near edge and up the left)
		double LoopS(double x, double z)
		{
			const double P = 4 * OX + 4 * OZ;
			if (std::abs(z + OZ) < 1e-6) return x + OX;
			if (std::abs(x - OX) < 1e-6) return 2 * OX + (z + OZ);
			if (std::abs(z - OZ) < 1e-6) return 2 * OX + 2 * OZ + (OX - x);
			return std::fmod(4 * OX + 2 * OZ + (OZ - z), P);
		}
		void BindStart()
		{
			View("bind"); bedTarget = 0;
			bd = {};
			bd.bkX = TX + 12; bd.bkY = Y0 + 1.7; bd.bkZ = TZ - 14;
			const double hx = bd.bkX + 8.15;
			const double dz[5] = { -9.4, -4.7, 0, 4.7, 9.4 };
			for (int k = 0; k < 5; ++k) { bd.holes[k][0] = hx; bd.holes[k][1] = bd.bkZ + dz[k]; }
			Scene::Hide(idBlock, false);
			PlaceBlock();
			Scene::Hide(idAwl, false); bd.awX = bd.holes[0][0] - 3; bd.awZ = bd.holes[0][1];
			Label(T("Punch the holes: hold on the pencil mark and push down"));
			ShowMark();
			// the chalk outline's points (opened cover plus turn-in): every half unit round the rectangle
			for (double x = -OX; x <= OX; x += .5) { bd.per.push_back({ x, -OZ }); bd.per.push_back({ x, OZ }); }
			for (double z = -OZ + .5; z < OZ; z += .5) { bd.per.push_back({ -OX, z }); bd.per.push_back({ OX, z }); }
			bd.cut.assign(bd.per.size(), 0);
			bd.perS.clear(); for (auto& [x, z] : bd.per) bd.perS.push_back(LoopS(x, z));
			bd.glue.assign(24 * 12, 0); g_pasteH.clear(); g_lastPX = 1e9;
		}
		// ---- the hide and the cover, painted live as the preview's drawHide() and paste() do: the plain leather
		// (Bind\hide.raw, made by art/hide_base.py), the chalk line where it isn't cut yet, the cuts, the paste
		struct Pix { int w = 0, h = 0; std::vector<std::uint8_t> px; };
		Pix g_hideBase;
		ID3D11ShaderResourceView *g_hideTex = nullptr, *g_coverTex = nullptr, *g_cleanTex = nullptr;
		double g_hideDrawn = -1, g_coverDrawn = -1; bool g_hideDirty = false, g_coverDirty = false, g_hideCleared = false;
		constexpr int HPW = 660, HPH = 480, CVW = 435, CVH = 270, CV0X = 112, CV0Y = 105;   // the hide's canvas; the cover's slice of it
		bool LoadHideBase()
		{
			if (!g_hideBase.px.empty()) return true;
			std::ifstream f("Data\\SKSE\\Plugins\\Hearthquill\\Bind\\hide.raw", std::ios::binary);
			std::uint32_t wh[2]{};
			if (!f.read(reinterpret_cast<char*>(wh), 8) || wh[0] != HPW || wh[1] != HPH) { logger::warn("Bind\\hide.raw missing: the hide keeps its own texture"); return false; }
			g_hideBase.w = HPW; g_hideBase.h = HPH; g_hideBase.px.resize((std::size_t)HPW * HPH * 4);
			f.read(reinterpret_cast<char*>(g_hideBase.px.data()), g_hideBase.px.size());
			return true;
		}
		void Blend(std::vector<std::uint8_t>& px, int W, int H, int x, int y, int r, int g, int b, float a)
		{
			if (x < 0 || y < 0 || x >= W || y >= H) return;
			auto* p = &px[((std::size_t)y * W + x) * 4];
			if (p[3] < 128) return;   // off the hide
			p[0] = (std::uint8_t)(p[0] * (1 - a) + r * a); p[1] = (std::uint8_t)(p[1] * (1 - a) + g * a); p[2] = (std::uint8_t)(p[2] * (1 - a) + b * a);
		}
		// a round-capped stroke: every pixel within w/2 of the segment takes the colour once
		void Stroke(std::vector<std::uint8_t>& px, std::vector<char>& hit, int W, int H, double x0, double y0, double x1, double y1, double w, int r, int g, int b, float a)
		{
			const double R = w / 2, dx = x1 - x0, dy = y1 - y0, L2 = dx * dx + dy * dy;
			for (int y = (int)std::floor(std::min(y0, y1) - R); y <= (int)std::ceil(std::max(y0, y1) + R); ++y)
				for (int x = (int)std::floor(std::min(x0, x1) - R); x <= (int)std::ceil(std::max(x0, x1) + R); ++x) {
					if (x < 0 || y < 0 || x >= W || y >= H) continue;
					const double t = L2 > 0 ? std::clamp(((x + .5 - x0) * dx + (y + .5 - y0) * dy) / L2, 0.0, 1.0) : 0;
					if (std::hypot(x + .5 - (x0 + dx * t), y + .5 - (y0 + dy * t)) > R) continue;
					char& h = hit[(std::size_t)y * W + x];
					if (h) continue;
					h = 1; Blend(px, W, H, x, y, r, g, b, a);
				}
		}
		void Swap(ID3D11ShaderResourceView*& slot, ID3D11ShaderResourceView* srv)
		{
			if (slot) g_oldTex.push_back({ 4, slot });
			slot = srv;
		}
		double HPX(double x) { return (x - (TX + 12) + 33) * 10; }   // the hide's canvas (the preview's px())
		double HPY(double z) { return (z - (TZ - 14) + 24) * 10; }
		void DrawHide()
		{
			if (!LoadHideBase()) return;
			auto px = g_hideBase.px;
			const double hx = TX + 12, hz = TZ - 14;
			// the cutting line, scribed into the grain with a stylus as a leatherworker marks it: a thin dark groove (a
			// hand's wobble in it) with a faint lit lip on its far side, gone wherever it has been cut; the spine folds
			// pressed in lighter, broken
			std::vector<char> cutNear((std::size_t)HPW * HPH, 0), hit((std::size_t)HPW * HPH, 0), lip((std::size_t)HPW * HPH, 0);
			for (std::size_t i = 0; i < bd.per.size(); ++i)
				if (bd.cut[i]) { const int cx = (int)HPX(bd.per[i].first + hx), cy = (int)HPY(bd.per[i].second + hz);
					for (int y = cy - 6; y <= cy + 6; ++y) for (int x = cx - 6; x <= cx + 6; ++x) if (x >= 0 && y >= 0 && x < HPW && y < HPH) cutNear[(std::size_t)y * HPW + x] = 1; }
			const double x0 = HPX(hx - OX), y0 = HPY(hz - OZ), x1 = HPX(hx + OX), y1 = HPY(hz + OZ);
			const double corner[5][2] = { { x0, y0 }, { x1, y0 }, { x1, y1 }, { x0, y1 }, { x0, y0 } };
			auto scribe = [&](double ax, double ay, double bx, double by, double run0, float depth, bool broken) {
				const double L = std::hypot(bx - ax, by - ay), nx = -(by - ay) / L, ny = (bx - ax) / L;
				double lx = ax, ly = ay;
				for (double t = 1; t <= L; t += 1) {
					const double run = run0 + t;
					const double wob = std::sin(run * .043) * .55 + std::sin(run * .17 + 1.3) * .25;   // (no ruler: a steady hand)
					const double x = ax + (bx - ax) * t / L + nx * wob, y = ay + (by - ay) * t / L + ny * wob;
					const bool gap = broken && std::fmod(run, 22.0) > 15;
					const bool skip = cutNear[(std::size_t)std::clamp((int)y, 0, HPH - 1) * HPW + std::clamp((int)x, 0, HPW - 1)];
					if (!gap && !skip) {
						const float press = depth * (float)(.75 + .25 * std::sin(run * .061 + .7));   // (it bears down unevenly)
						Stroke(px, lip, HPW, HPH, lx + nx * 1.6, ly + ny * 1.6, x + nx * 1.6, y + ny * 1.6, 1.2, 214, 182, 140, .22f * press);
						Stroke(px, hit, HPW, HPH, lx, ly, x, y, 2.0, 34, 20, 11, .62f * press);
					}
					lx = x; ly = y;
				}
			};
			double run = 0;
			for (int e = 0; e < 4; ++e) {
				scribe(corner[e][0], corner[e][1], corner[e + 1][0], corner[e + 1][1], run, 1.f, false);
				run += std::hypot(corner[e + 1][0] - corner[e][0], corner[e + 1][1] - corner[e][1]);
			}
			for (const double dx : { -SP, SP }) { std::fill(hit.begin(), hit.end(), 0); std::fill(lip.begin(), lip.end(), 0); scribe(HPX(hx + dx), HPY(hz - OZ + 2), HPX(hx + dx), HPY(hz + OZ - 2), dx * 37, .5f, true); }
			// the cuts: the leather parted - a dark split, its raw edge a narrow pale tan either side
			for (const auto [w, r, g, b, a] : { std::tuple{ 4.0, 176, 140, 100, .7f }, std::tuple{ 2.0, 22, 12, 6, 1.f } }) {
				std::fill(hit.begin(), hit.end(), 0);
				for (std::size_t i = 1; i < bd.trail.size(); ++i) {
					const auto& p = bd.trail[i - 1]; const auto& q = bd.trail[i];
					if (p.first > 1e8 || q.first > 1e8) continue;
					Stroke(px, hit, HPW, HPH, HPX(p.first), HPY(p.second), HPX(q.first), HPY(q.second), w, r, g, b, a);
				}
			}
			if (g_hideCleared)   // the cover taken out of it
				for (int y = (int)y0 + 1; y < (int)y1 - 1; ++y) for (int x = (int)x0 + 1; x < (int)x1 - 1; ++x) px[((std::size_t)y * HPW + x) * 4 + 3] = 0;
			if (auto* srv = Render3D::MakeTexture(HPW, HPH, px)) { Swap(g_hideTex, srv); Scene::LookOf(idHide).skin = srv; }
		}
		// the cut cover: its slice of the plain leather (no chalk, no cut marks), the paste a thin milky sheen over it
		void DrawCover(bool paste)
		{
			if (!LoadHideBase()) return;
			std::vector<std::uint8_t> px((std::size_t)CVW * CVH * 4);
			for (int y = 0; y < CVH; ++y) for (int x = 0; x < CVW; ++x) {
				const auto* s = &g_hideBase.px[((std::size_t)(y + CV0Y) * HPW + x + CV0X) * 4];
				auto* d = &px[((std::size_t)y * CVW + x) * 4];
				if (s[3] < 128) { d[0] = 0x4a; d[1] = 0x2f; d[2] = 0x1d; } else { d[0] = s[0]; d[1] = s[1]; d[2] = s[2]; }
				d[3] = 255;
			}
			if (!paste) {
				if (!g_cleanTex) g_cleanTex = Render3D::MakeTexture(CVW, CVH, px);
				for (Scene::Id id : { idBack, idSpine, idFront }) Scene::LookOf(id).skin = g_cleanTex;
				return;
			}
			// the paste: the leather darkened where it's wet, a milky film over it, lit as a raised, glossy layer (its
			// edges catch the light on one side and shade on the other, a sharp highlight where it bulges)
			if (g_pasteH.size() == (std::size_t)CVW * CVH) {
				const float Lx = -.45f, Ly = -.55f, Lz = .7f, Hl = std::sqrt(Lx * Lx + Ly * Ly + (Lz + 1) * (Lz + 1));
				const float hx = Lx / Hl, hy = Ly / Hl, hz = (Lz + 1) / Hl;
				for (int y = 1; y < CVH - 1; ++y) for (int x = 1; x < CVW - 1; ++x) {
					const float h = g_pasteH[(std::size_t)y * CVW + x];
					if (h <= .01f) continue;
					const float gx = g_pasteH[(std::size_t)y * CVW + x + 1] - g_pasteH[(std::size_t)y * CVW + x - 1];
					const float gy = g_pasteH[(std::size_t)(y + 1) * CVW + x] - g_pasteH[(std::size_t)(y - 1) * CVW + x];
					float nx = -gx * 3.5f, ny = -gy * 3.5f, nz = 1.f; const float nl = std::sqrt(nx * nx + ny * ny + nz * nz); nx /= nl; ny /= nl; nz /= nl;
					const float dif = nx * Lx + ny * Ly + nz * Lz, spec = std::pow(std::max(0.f, nx * hx + ny * hy + nz * hz), 60.f);
					const float wet = std::min(1.f, h * 4), film = .38f * std::min(1.f, h * 2.5f);
					auto* d = &px[((std::size_t)y * CVW + x) * 4];
					for (int k = 0; k < 3; ++k) {
						float c = d[k] * (1 - .28f * wet);                                  // soaked in
						c = c * (1 - film) + (k == 0 ? 232.f : k == 1 ? 222.f : 196.f) * film;   // the milky paste
						c *= .82f + .32f * (dif - .55f) * 2.f * wet + .18f;                  // its body, lit
						c += 255.f * spec * .85f * wet;                                     // wet shine
						d[k] = (std::uint8_t)std::clamp(c, 0.f, 255.f);
					}
				}
			}
			if (auto* srv = Render3D::MakeTexture(CVW, CVH, px)) { Swap(g_coverTex, srv); for (Scene::Id id : { idBack, idSpine, idFront }) Scene::LookOf(id).skin = srv; }
		}

		void StartCut()
		{
			bd.phase = "cut"; View("cut");
			Scene::Hide(idBlock, true); for (int k = 0; k < 5; ++k) { Scene::Hide(idHole[k], true); Scene::Hide(idMark[k], true); }
			for (int k = 2; k <= 5; ++k) Scene::Hide(idSew[k], true);
			Scene::Hide(idNeedle, true); Scene::Hide(idAwl, true);
			Scene::Hide(idHide, false); Scene::Place(idHide, L(HX, Y0 + .12, HZ), {});
			g_hideCleared = false; DrawHide();
			Audio::Play({ "hide_0", .6f, 1.f });
			Scene::Hide(idShears, false); Scene::Hide(idShearsB, false); bd.shX = HX - OX - 5; bd.shZ = HZ - OZ;
			Label(T("Cut the cover from this run's Leather: shears along the scored line"));
		}
		std::pair<double, double> Nearest(double lx, double lz)
		{
			double qx = std::clamp(lx, -OX, OX), qz = std::clamp(lz, -OZ, OZ);
			if (lx > -OX && lx < OX && lz > -OZ && lz < OZ) {
				const double d[4] = { lx + OX, OX - lx, lz + OZ, OZ - lz }, m = std::min({ d[0], d[1], d[2], d[3] });
				if (m == d[0]) qx = -OX; else if (m == d[1]) qx = OX; else if (m == d[2]) qz = -OZ; else qz = OZ;
			}
			return { qx, qz };
		}
		void CutTo(double x, double z)
		{
			const double lx = x - HX, lz = z - HZ;
			const auto [qx, qz] = Nearest(lx, lz);
			const double d = std::hypot(lx - qx, lz - qz);
			if (d > 5) { bd.shX = x; bd.shZ = z; bd.trail.push_back({ 1e9, 1e9 }); bd.lastS = -1; Label(T("Bring the shears to the scored line")); return; }
			const double cx = HX + qx + (lx - qx) * .33, cz = HZ + qz + (lz - qz) * .33;
			double fx = cx, fz = cz;
			if (!bd.trail.empty() && bd.trail.back().first < 1e8 && std::hypot(cx - bd.trail.back().first, cz - bd.trail.back().second) <= 4) { fx = bd.trail.back().first; fz = bd.trail.back().second; }
			const double Ln = std::hypot(cx - fx, cz - fz);
			const int    n = std::max(1, (int)std::ceil(Ln / .25));
			{   // what's cut: the stretch of the line the shears went along since the last moment, measured round the line
				// itself (wobbling off it doesn't widen it), and so cut all the way round just as the cut meets its start
				const double P = 4 * OX + 4 * OZ, sNow = LoopS(qx, qz);
				double a = sNow, b = sNow;
				if (bd.lastS >= 0) {
					const double ds = std::fmod(sNow - bd.lastS + P * 1.5, P) - P / 2;
					if (std::abs(ds) <= 4) { a = ds >= 0 ? bd.lastS : bd.lastS + ds; b = a + std::abs(ds); }
				}
				for (std::size_t i = 0; i < bd.per.size(); ++i)
					if (std::fmod(bd.perS[i] - (a - .26) + P * 2, P) <= (b - a) + .52) bd.cut[i] = 1;
				bd.lastS = sNow;
			}
			if (Ln > .05) { bd.devSum += d * n; bd.devN += n; }
			// a bite of the blades every so far along the cut
			double& s_snip = bd.snipP;
			s_snip += Ln;
			if (s_snip > 2.4) {   // a blade's length: the shears close - each snip a bite as you cut, quicker and sharper cut quick
				const double fast = std::clamp((g_t - bd.biteT) > 0 ? 2.4 / (g_t - bd.biteT) / 20.0 : 1.0, 0.0, 1.0);   // (blade-lengths a second, over 20)
				s_snip = 0; bd.biteT = g_t;
				const int n = std::max(1, Audio::Count("snip_"));
				Audio::Play({ "snip_" + std::to_string(std::rand() % n), static_cast<float>(.65 + .25 * fast),
					static_cast<float>(.8 + .16 * fast + (std::rand() % 100) / 100.0 * .06) });
			}
			// the blades point along the chalk line (its edge at the nearest point), the way the cut is going
			{
				const bool alongX = std::abs(std::abs(qz) - OZ) < 1e-6 && std::abs(qx) < OX - .4;
				const double mx = cx - fx, mz = cz - fz;
				double tx = alongX ? 1 : 0, tz = alongX ? 0 : 1;
				const double m = tx * mx + tz * mz;
				if (std::abs(m) > .05) bd.shSign = m < 0 ? -1 : 1;
				tx *= bd.shSign; tz *= bd.shSign;
				bd.shWant = std::atan2(tz, tx);
			}
			bd.trail.push_back({ cx, cz });
			bd.shX = cx; bd.shZ = cz;
			g_hideDirty = true;
		}
		double CutCoverage()
		{
			// a lone point the blades stepped over (cut either side of it) counts as cut: what's left is a real gap
			std::vector<std::size_t> fill;
			for (std::size_t i = 0; i < bd.per.size(); ++i) {
				if (bd.cut[i]) continue;
				bool lo = false, hi = false;   // cut on either side along its edge
				const bool horiz = std::abs(std::abs(bd.per[i].second) - OZ) < 1e-6;
				for (std::size_t j = 0; j < bd.per.size() && !(lo && hi); ++j) {
					if (!bd.cut[j]) continue;
					const double ax = bd.per[j].first - bd.per[i].first, az = bd.per[j].second - bd.per[i].second;
					const double along = horiz ? ax : az, across = horiz ? az : ax;
					if (std::abs(across) > .6 && std::hypot(ax, az) > .8) continue;   // (another edge, but a corner's neighbours count)
					if (std::hypot(ax, az) > .6) continue;   // (only a lone point between two cut ones)
					(along < 0 ? lo : hi) = true;
				}
				if (lo && hi) fill.push_back(i);
			}
			for (auto i : fill) { bd.cut[i] = 1; g_hideDirty = true; }
			double s = 0; for (char c : bd.cut) s += c; return s / bd.per.size();
		}
		void PlaceRig();
		void FinishCut()
		{
			bd.cutScore = std::clamp((int)std::round(100 - std::max(0.0, bd.devSum / std::max(1.0, bd.devN) - .3) * 30), 0, 100);
			Scene::Hide(idShears, true); Scene::Hide(idShearsB, true);
			Label(bd.cutScore >= 80 ? T("A clean cut") : bd.cutScore >= 50 ? T("A little wavy") : T("Ragged edges"), bd.cutScore >= 50 ? 1 : 2);
			// the cut piece stays lying where it was cut, the rest of the hide round it (the hole showed bare wood until the
			// cover came in)
			g_hideCleared = true; DrawHide();
			Audio::Play({ "snip_end", .8f, 1.f });
			DrawCover(false); PlaceRig();
			for (Scene::Id id : { idBack, idSpine, idFront }) Scene::Hide(id, false);
			After(.9, [] {
				Scene::Hide(idHide, true); bd.phase = "glue"; View("cover");
				DrawCover(true);
				Scene::Hide(idBrush, false); bd.brX = HX + OX + 4; bd.brZ = HZ;
				Label(T("Brush paste over the leather"));
			});
		}
		// the paste goes on where the brush goes, as wide as its bristles (radius 1): stamped along the stroke into a height
		// map on the cover's texture (DrawCover shades it as a wet, raised film). The 24 x 12 cells score the coverage.
		void PasteStamp(double lx, double lz)
		{
			if (g_pasteH.size() != (std::size_t)CVW * CVH) g_pasteH.assign((std::size_t)CVW * CVH, 0.f);
			const double cx = (lx + OX) * 10, cy = (lz + OZ) * 10, R = 12.5;   // pixels: 10 to a unit
			for (int y = (int)(cy - R); y <= (int)(cy + R); ++y) for (int x = (int)(cx - R); x <= (int)(cx + R); ++x) {
				if (x < 0 || y < 0 || x >= CVW || y >= CVH) continue;
				const double d = std::hypot(x + .5 - cx, y + .5 - cy) / R;
				if (d >= 1) continue;
				const float wob = .85f + .15f * (float)std::sin(x * .9 + y * 1.3) * (float)std::cos(x * .37 - y * .53);
				float& h = g_pasteH[(std::size_t)y * CVW + x];
				h = std::max(h, (float)std::pow(1 - d * d, .6) * wob);
			}
		}
		double Paste(double x, double z)
		{
			const double lx = x - HX, lz = z - HZ;
			const double fx = g_lastPX < 1e8 ? g_lastPX : lx, fz = g_lastPX < 1e8 ? g_lastPZ : lz;
			const double L = std::hypot(lx - fx, lz - fz);
			const int steps = std::max(1, (int)std::ceil(L / .3));
			for (int k = 1; k <= steps; ++k) PasteStamp(fx + (lx - fx) * k / steps, fz + (lz - fz) * k / steps);
			g_lastPX = lx; g_lastPZ = lz; g_coverDirty = true;
			int n = 0;
			for (int r = 0; r < 12; ++r) for (int c = 0; c < 24; ++c) {
				const double cx = -OX + (c + .5) * 2 * OX / 24, cz = -OZ + (r + .5) * 2 * OZ / 12;
				char& g = bd.glue[r * 24 + c];
				if (!g) {   // brushed where the paste covers the cell's middle
					const int px = std::clamp((int)((cx + OX) * 10), 0, CVW - 1), py = std::clamp((int)((cz + OZ) * 10), 0, CVH - 1);
					if (!g_pasteH.empty() && g_pasteH[(std::size_t)py * CVW + px] > .2f) g = 1;
				}
				n += g;
			}
			return n / (24.0 * 12);
		}
		void PlaceRig()
		{
			const V rig = L(HX, Y0 + .2, HZ);
			const Q qs = RotZ3(std::min(1.0, bd.fold * 2) * PI / 2), qf = qs * RotZ3(std::max(0.0, bd.fold * 2 - 1) * PI / 2);
			const V sp = rig + V{ -SP, 0, 0 };
			const V fr = sp + qs.Rotate({ 2 * SP, 0, 0 });
			Scene::Place(idBack, rig, {}); Scene::Place(idBackP, rig, {});
			Scene::Place(idSpine, sp, qs); Scene::Place(idSpineP, sp, qs);
			Scene::Place(idFront, fr, qf); Scene::Place(idFrontP, fr, qf);
		}
		void StartPlace()
		{
			bd.phase = "place"; Scene::Hide(idBrush, true);
			bd.homeX = HX - SP - .25 - 9; bd.homeY = Y0 + .2 + 1.7; bd.homeZ = HZ;
			bd.bkX = bd.homeX; bd.bkY = Y0 + 1.7 + .2; bd.bkZ = HZ + 27;
			Scene::Hide(idBlock, false); for (int k = 0; k < 5; ++k) Scene::Hide(idHole[k], false); for (int k = 2; k <= 5; ++k) Scene::Hide(idSew[k], false);
			Label(T("Drag the sewn book onto the pasted leather"));
		}
		void BindFrame(double dt, float my, bool down, bool pressed, bool released)
		{
			const auto& ph = bd.phase;
			double hx, hz;
			if (ph == "punch" || ph == "sew") {
				// the awl strikes and rises (k < .35), else drifts over the hole to punch next
				const int tk = std::min(bd.next, 4);
				const double k = g_t - bd.hitT;
				double& ax = bd.awX; double& az = bd.awZ;
				if (ph == "punch") {
					// held on the mark, the awl follows the mouse down; through the board it punches the hole
					if (bd.pushing) {
						float sw, sh; Overlay::ScreenSize(sw, sh);
						if (down) bd.depth = std::clamp((my - bd.pushY) / (sh * .14), 0.0, 1.0);
						if (down && bd.depth >= 1) {
							const int t = bd.next;
							bd.pushing = false; bd.hitT = g_t;
							Scene::Hide(idHole[t], false);
							Audio::Take("awl_", .75f, .08f);   // the pierce through the sheets
							if (++bd.next < 5) Label(hq::tr::F("Punched %d of 5", bd.next), 1);
							else { Scene::Hide(idAwl, true); bd.phase = "sew"; bd.ndX = bd.holes[0][0] + 6; bd.ndY = TOP() + 10; bd.ndZ = bd.holes[0][1]; Scene::Hide(idNeedle, false); Label(T("Sew the string through each hole in turn: click the hole the needle waits over"), 1); }
							ShowMark();
							return;
						}
						if (!down) { bd.pushing = false; Label(T("Push it all the way through"), 2); }
					} else {
						bd.depth = std::max(0.0, bd.depth - dt * 4);   // springs back up
						if (k > .35) { ax += (bd.holes[tk][0] - ax) * std::min(1.0, dt * 8); az += (bd.holes[tk][1] - az) * std::min(1.0, dt * 8); }
					}
					Scene::Place(idAwl, L(ax, TOP() + 4 - bd.depth * 4.6, az), {});
					Meter((float)bd.depth, 1.f, 1.f);
				}
				if (ph == "punch" && pressed && !bd.pushing && HitY(TOP(), hx, hz)) {
					const int t = bd.next;
					if (std::hypot(hx - bd.holes[t][0], hz - bd.holes[t][1]) > 3) { Label(T("Hold on the pencil mark"), 2); return; }
					bd.pushing = true; bd.pushY = my; bd.depth = 0; ax = bd.holes[t][0]; az = bd.holes[t][1];
					Label(T("Push down"));
					return;
				}
				if (ph == "sew") {
					// the needle (12 long, its middle at the origin) hovers over the next hole; sent, it goes down through
					// the hole, comes up round the spine and draws the string tight, and the stitch is there
					const double k = g_t - bd.sewT;
					const int    t = bd.sewing ? bd.sewHole : std::min(bd.si, 4);
					double nx = bd.ndX, ny = bd.ndY, nz = bd.ndZ;
					if (bd.sewing) {
						const double hx0 = bd.holes[t][0], hz0 = bd.holes[t][1];
						if (k < .4) { nx = hx0; nz = hz0; ny = TOP() + 8 - std::sin(k / .4 * PI / 2) * 9; }               // down through
						else if (k < .9) { const double u = (k - .4) / .5; nx = hx0 + std::sin(u * PI) * 6; nz = hz0; ny = TOP() - 1 + u * 13; }   // round the spine, up
						else ny = TOP() + 12;
						if (k >= .4 && !bd.sewPulled) { bd.sewPulled = true; Audio::Take("needle_", .65f, .07f); }   // the thread drawn through
						if (k >= .65 && !bd.sewShown) { bd.sewShown = true; if (t >= 1) Scene::Hide(idSew[t + 1], false); }   // the run from the last hole and the wrap
						if (k >= 1.0) {
							bd.sewing = false; ++bd.si;
							if (bd.si < 5) Label(hq::tr::F("Stitch %d of 5", bd.si), 1);
							else { Scene::Hide(idNeedle, true); bd.phase = "tied"; Label(T("Tied off"), 1); After(1.8, StartCut); }
						}
					} else {
						nx += (bd.holes[t][0] - nx) * std::min(1.0, dt * 6); nz += (bd.holes[t][1] - nz) * std::min(1.0, dt * 6);
						ny += (TOP() + 8 + std::sin(g_t * 2.4) * .5 - ny) * std::min(1.0, dt * 6);
					}
					bd.ndX = nx; bd.ndY = ny; bd.ndZ = nz;
					// coming round the spine it leans the way it's going, eye trailing; the string is drawn from its real eye
					const double lean = bd.sewing && k > .4 && k < .9 ? std::sin((k - .4) / .5 * PI) * .5 : 0;
					bd.ndQ = RotYL(lean);
					if (bd.phase == "sew") Scene::Place(idNeedle, L(nx, ny, nz), bd.ndQ);
					if (pressed && !bd.sewing && bd.si < 5 && HitY(TOP(), hx, hz)) {
						if (std::hypot(hx - bd.holes[bd.si][0], hz - bd.holes[bd.si][1]) > 3) { Label(T("Pass the needle through the hole it waits over"), 2); return; }
						bd.sewing = true; bd.sewShown = false; bd.sewPulled = false; bd.sewT = g_t; bd.sewHole = bd.si;
					}
				}
				return;
			}
			if (!HitY(Y0 + .2, hx, hz)) return;
			if (ph == "cut") {
				if (pressed) { bd.drag = true; bd.trail.push_back({ 1e9, 1e9 }); bd.lastS = -1; CutTo(hx, hz); }
				else if (bd.drag && down) {
					CutTo(hx, hz);
					const double c = CutCoverage();
					Label(c >= 1 ? std::string(T("Cut 100%")) : hq::tr::F("Cut %d%% - follow the scored line all the way round", std::min(99, (int)std::floor(c * 100))));
					if (c >= 1) {   // cut all the way round, by the player's own hand (short stepped-over gaps count: CutCoverage)
						Label(T("Cut 100%"));
						bd.drag = false; bd.phase = "cutdone"; FinishCut();
					}
				} else if (!bd.drag) { bd.shX = hx; bd.shZ = hz; }
				if (released) bd.drag = false;
				// RuinsScissor01 lies flat with its blades along +x (tips at x 22, the rings at -22): stood up on its edge,
				// tips a little down, turned to the cut. The cut is made at the crotch of the blades, ahead of the pivot.
				{
					double dA = bd.shWant - bd.shA; dA = std::atan2(std::sin(dA), std::cos(dA));
					bd.shA += dA * std::min(1.0, dt * 14);
				}
				const double lift = bd.drag ? 1.7 : 4;
				const double dx = std::cos(bd.shA), dz = std::sin(bd.shA);   // the blades' way, on the board (three's x, z)
				// each snip a bite: the shears push in and dip as the blades close, and ease back
				const double bt = (g_t - bd.biteT) / .16, bite = bt >= 0 && bt < 1 ? std::sin(bt * PI) : 0;
				const V at = L(bd.shX - dx * (2.2 - bite * .8), Y0 + lift - bite * .3, bd.shZ - dz * (2.2 - bite * .8));
				// the blades: opening as the shears go on along the line, shut at each blade's length (the snip) - a half
				// turned about the pivot each way (ShearsA one way, B the other; 0 as the game's mesh lies, a little open)
				double want = -.06;   // at rest: a little open
				if (bd.drag) {
					const double u = std::clamp(bd.snipP / 2.4, 0.0, 1.0);
					want = u < .7 ? .06 - .26 * std::sin(u / .7 * PI / 2) : -.2 + .26 * (u - .7) / .3;   // open wide, then close on the cut
					if (g_t - bd.biteT < .1) want = .06;                                                     // shut as it snips
				}
				bd.shOpen += (want - bd.shOpen) * std::min(1.0, dt * 30);
				const Q base = RotZL(-bd.shA) * RotYL(.18 + bite * .14) * RotX(1.35);
				Scene::Place(idShears, at, base * RotZL(bd.shOpen), .32f);
				Scene::Place(idShearsB, at, base * RotZL(-bd.shOpen), .32f);
			} else if (ph == "glue") {
				// the brush in hand: pressed, or the button still held from the cut (that press came before the paste step,
				// so it never counted - the brush wouldn't take until you let go and pressed again)
				Scene::Hide(idBrush, false);
				if (pressed || (down && !bd.drag)) { bd.drag = true; g_lastPX = 1e9; }
				if (released) { bd.drag = false; g_lastPX = 1e9; }
				// the brush's sound follows how fast it's moving on the leather
				{
					static double s_px = hx, s_pz = hz, s_v = 0;
					const double sp = dt > 0 ? std::hypot(hx - s_px, hz - s_pz) / dt : 0;
					s_px = hx; s_pz = hz;
					// the brush's sound is its stroke: the paste played as fast as the brush moves (a scrub - slow strokes a
					// slow, thick drag, quick ones quick and wet), silent the moment it stops
					const double want = bd.drag && down ? std::min(1.4, sp / 22.0) : 0.0;
					s_v += (want - s_v) * std::min(1.0, dt * (want > s_v ? 25 : 18));
					if (s_v < .03) Audio::SetLoop("loop_glue", 0.f);
					else Audio::SetLoop("loop_glue", static_cast<float>(std::min(1.0, std::sqrt(s_v))) * .8f, static_cast<float>(.45 + .6 * s_v));
				}
				bd.brX = hx; bd.brZ = hz;
				Scene::Place(idBrush, L(hx, bd.drag ? Y0 + .25 : Y0 + 4, hz), {});
				if (bd.drag && down) {
					const double c = Paste(hx, hz);
					Label(hq::tr::F("Pasted %d%%", (int)std::round(std::min(1.0, c / .85) * 100)));
					if (c >= .85) {   // (85% of it: the last corners were hard to find, the paste on them hard to see)
						bd.drag = false; bd.phase = "pasted"; Label(T("Pasted"), 1); DrawCover(true); g_coverDirty = false;
						Audio::SetLoop("loop_glue", 0.f);
						After(.6, StartPlace);
					}
				}
			} else if (ph == "place") {
				if (pressed && std::hypot(hx - bd.bkX, hz - bd.bkZ) < 14) { bd.drag = true; bd.dragDx = bd.bkX - hx; bd.dragDz = bd.bkZ - hz; }
				if (bd.drag && down) { bd.bkX = hx + bd.dragDx; bd.bkY = Y0 + 1.7 + 1.6; bd.bkZ = hz + bd.dragDz; }
				if (released && bd.drag) {
					bd.drag = false;
					if (std::hypot(bd.bkX - bd.homeX, bd.bkZ - bd.homeZ) < 3.5) {
						bd.bkX = bd.homeX; bd.bkY = bd.homeY; bd.bkZ = bd.homeZ; bd.phase = "fold";
						Audio::Take("place_", .75f, .05f);
						Label(T("Fold the leather over: drag the free side across the book"), 1);
					} else { bd.bkY = Y0 + 1.7 + .2; Label(T("Set it on the leather, spine to the fold line")); }
				}
				PlaceBlock();
			} else if (ph == "fold") {
				if (pressed && hx > HX + SP - 2) { bd.drag = true; bd.foldDragX = hx; Audio::Take("leather_", .6f, .06f); }
				if (bd.drag && down) {
					bd.fold = std::clamp(bd.foldBase + (bd.foldDragX - hx) / 24, 0.0, 1.0);
					if (bd.fold >= .5 && !bd.coverClean) { bd.coverClean = true; DrawCover(false); }   // past upright its outside shows: clean leather (the paste is inside now)
					if (bd.fold >= .97) {
						bd.fold = 1; bd.drag = false; bd.phase = "done"; bd.pT = g_t; Label(T("Folded over"), 1);
						Audio::Take("leather_", .5f, .06f); After(.25, [] { Audio::Play({ "bookclose_0", .75f, 1.f }); });
					}
				}
				if (released) { bd.foldBase = bd.fold; bd.drag = false; }
			}
			if (ph == "done") {
				const double k = g_t - bd.pT;
				if (k > .5 && !bd.coverShown) {
					bd.coverShown = true;
					for (Scene::Id id : { idBack, idSpine, idFront, idBlock }) Scene::Hide(id, true);
					for (int i = 0; i < 5; ++i) Scene::Hide(idHole[i], true);
					for (int i = 2; i <= 5; ++i) Scene::Hide(idSew[i], true);
					Scene::Hide(idBook, false);
					V lo, hi;
					const double lift = Scene::Bounds(idBook, lo, hi) ? -lo.z : 2;
					Scene::Place(idBook, L(bd.bkX, Y0 + .2, bd.bkZ) + V{ 0, 0, lift }, RotY3(PI));
					Label(T("Bound"), 1);
				}
				if (k > 2.4 && !bd.sent) { bd.sent = true; Label(""); NextStep(bd.cutScore); }
			}
			if (g_hideDirty && g_t - g_hideDrawn > .05 && ph == "cut") { g_hideDirty = false; g_hideDrawn = g_t; DrawHide(); }
			if (g_coverDirty && g_t - g_coverDrawn > .05 && ph == "glue") { g_coverDirty = false; g_coverDrawn = g_t; DrawCover(true); }
			PlaceRig();
		}

		// ================================================================ the run (startStep / finish)
		const char* STEPS[4][2] = {
			{ N_("Ink the type"), N_("Roll the ink over the type: <b>hold and drag</b>, any way round. Even it out, don't flood it, then <b>Done</b>.") },
			{ N_("Lay the paper"), N_("Drag the sheet onto the inked type and let go: lined up, it lies square. <b>Each copy is a sheet of its own.</b>") },
			{ N_("Pull the press"), N_("Two pulls. <b>Hold and drag right</b> to haul the bar round, and let go in the <b>gold band</b>.") },
			{ N_("Bind the book"), N_("Punch the holes (<b>hold and push down</b>), sew them, cut the cover along the scored line, paste it, set the book on and fold the leather over.") } };

		void StartStep(int i)
		{
			g_step = i;
			{
				std::lock_guard lk(g_hudMtx); g_hud.step = i; g_hud.title = T(STEPS[i][0]); g_hud.hint = T(STEPS[i][1]);
				g_hud.sheet = (i == 1 || i == 2) && g_copies > 1 ? hq::tr::F("Sheet %d of %d", g_sheet + 1, g_copies) : "";
			}
			if (i == 0) InkStart(); else if (i == 1) PaperStart(); else if (i == 2) PullStart(); else BindStart();
		}

		void Finish();
		void PutAway();
		std::string g_result; bool g_resultUp = false;
		void NextStep(double score)
		{
			g_scores.push_back(score);
			{ std::lock_guard lk(g_hudMtx); for (std::size_t k = 0; k < g_scores.size() && k < 4; ++k) g_hud.scores[k] = g_scores[k]; g_hud.done = (int)g_scores.size(); }
			if (g_scores.size() >= 4) Finish(); else After(.4, [n = (int)g_scores.size()] { StartStep(n); });
		}

		void Close()
		{
			g_running = false;
			Audio::StopAll();
			Scene::Close();
			for (auto& [n, t] : g_oldTex) if (t) t->Release();
			g_oldTex.clear();
			if (g_formeTex) { g_formeTex->Release(); g_formeTex = nullptr; }
			if (g_printTex) { g_printTex->Release(); g_printTex = nullptr; }
			for (auto* t : { &g_hideTex, &g_coverTex, &g_cleanTex }) if (*t) { (*t)->Release(); *t = nullptr; }
		}

		// finish(): the copies go to the player's pack, the materials are used up; the menu comes back with the result
		void Finish()
		{
			double avg = 0; for (double s : g_scores) avg += s; avg /= 4;
			// smudged is the ink's fault: badly inked type smudges the copies whatever the rest averages
			auto grade = g_scores.size() > 0 && g_scores[0] < 25 ? rules::Grade::Smudged : rules::GradeOf(avg);
			if (grade == rules::Grade::Fine)
				for (double sc : g_scores) if (sc < rules::kFineFloor) { grade = rules::Grade::Good; break; }
			auto& st = GetState();
			auto  j = nlohmann::json::parse(st.page.empty() ? "{}" : st.page, nullptr, false);
			std::string result;
			if (j.is_object() && j["lib"].is_array() && g_book < (int)j["lib"].size()) {
				const auto& b = j["lib"][g_book];
				const std::string gname = rules::GradeName(grade);
				const auto nd = rules::NeedsFor(g_pages, g_copies);   // the materials for this run (the menu measured the pages)
				const int take[5] = { nd.paper, nd.ink, nd.charcoal, nd.strips, nd.leather };
				for (int i = 0; i < 5; ++i) j["inv"][rules::kItems[i].key] = j["inv"].value(rules::kItems[i].key, 0) - take[i];
				const double    effChars = g_book < (int)st.lib.size() ? st.lib[g_book].effChars : 0.0;
				const long long value = rules::BookValue(static_cast<std::size_t>(effChars), rules::LevelOf(j.value("xp", 0)), grade);
				char hint[384];
				std::snprintf(hint, sizeof hint, T("Ink %d \xC2\xB7 Paper %d \xC2\xB7 Press %d \xC2\xB7 Binding %d \xE2\x86\x92 average %d. Fine is 85+ with no step under 70, Smudged is under 50 (or Ink under 25). Each copy is worth %lldg: they're in your pack, for any merchant who buys books."),
					(int)std::round(g_scores[0]), (int)std::round(g_scores[1]), (int)std::round(g_scores[2]), (int)std::round(g_scores[3]), (int)std::round(avg), value);
				result = (g_copies > 1 ? hq::tr::F("%s: %d copies of \"%s\"", T(gname.c_str()), g_copies, b.value("title", "").c_str()) : hq::tr::F("%s: 1 copy of \"%s\"", T(gname.c_str()), b.value("title", "").c_str())) + "\n" + hint;
				sync::FromPage(j.dump());
				// the copies: real books in the pack, for any merchant who buys books (on the game's thread)
				SKSE::GetTaskInterface()->AddTask([book = g_book, gname, n = g_copies] { sync::GiveCopies(book, gname.c_str(), n); });
				// the result card, over the scene (Hearthenchant's): the menu comes back when it's put away
				std::lock_guard lk(g_hudMtx);
				g_hud.result = true; g_hud.resTitle = b.value("title", ""); g_hud.resGrade = T(gname.c_str());
				Audio::Play({ "complete_0", .7f, 1.f });   // Skyrim's skill-up chime: the book's done
				g_hud.resGradeIdx = grade == rules::Grade::Smudged ? 0 : grade == rules::Grade::Good ? 1 : 2; g_hud.resAvg = avg;
				char line[160];
				std::snprintf(line, sizeof line, T("<b>%d</b> %s \xC2\xB7 each worth <b>%lldg</b>"), g_copies, g_copies > 1 ? T("copies") : T("copy"), value);
				g_hud.resLine = line;
				g_hud.meter = false; g_hud.mark = g_hud.thread = g_hud.glue = false; g_hud.label.clear();
			}
			g_result = std::move(result);
			g_resultUp = true;
			if (!g_hud.result) PutAway();   // (no book to show: straight back)
		}
		void PutAway()
		{
			Close();
			hq::menu::ShowResult(g_result);
			hq::webmenu::SetResult(g_result);
			hq::overlay::Open("print");
		}

		void Abort()   // Esc, or the scene's menu went away: nothing used, nothing printed
		{
			if (!g_running) return;
			Close();
			hq::overlay::Open("print");
		}
	}

	namespace
	{
		// The library round the press, lit by the time of day in the game: daylight through the windows on the left by
		// day (warm at dawn and dusk), and by night a dim moon in the windows and the lantern over the bench.
		float g_day = 1.f;
		void TimeLight(Render3D::Frame& place)
		{
			float h = 12.f;
			if (auto* cal = RE::Calendar::GetSingleton()) h = cal->GetHour();
			auto ss = [](float a, float b, float x) { const float t = std::clamp((x - a) / (b - a), 0.f, 1.f); return t * t * (3 - 2 * t); };
			const float day = ss(5.f, 7.f, h) * (1.f - ss(18.5f, 20.5f, h));
			const float edge = day * (1.f - day) * 4.f;   // dawn and dusk: the light warms
			g_day = day;
			const float dayKey[3]{ 1.35f, 1.3f, 1.22f }, duskKey[3]{ 1.25f, .82f, .5f }, nightKey[3]{ .1f, .12f, .2f };
			const float daySky[3]{ .34f, .35f, .38f }, nightSky[3]{ .045f, .05f, .07f };
			for (int k = 0; k < 3; ++k) {
				const float dk = dayKey[k] * (1 - edge) + duskKey[k] * edge;
				place.keyColor[k] = nightKey[k] + (dk - nightKey[k]) * day;
				place.sky[k] = nightSky[k] + (daySky[k] - nightSky[k]) * day;
				place.ground[k] = place.sky[k] * .5f;
			}
			const float d[3]{ .12f, -.72f, .68f }; const float l = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);   // in through the gable's windows
			for (int k = 0; k < 3; ++k) place.keyDir[k] = d[k] / l;
			place.backdrop[0] = .045f; place.backdrop[1] = .04f; place.backdrop[2] = .035f;
			// the hearth on the right, behind the press: its glow from dusk, a little even by day
			const float lamp = .15f + .85f * (1 - day);
			place.lamp[0] = 232; place.lamp[1] = -256; place.lamp[2] = 45; place.lamp[3] = 760;
			place.lampColor[0] = 1.55f * lamp; place.lampColor[1] = 1.02f * lamp; place.lampColor[2] = .55f * lamp;
			logger::info("print run: hour {:.1f}, daylight {:.2f}", h, day);
		}
	}

	namespace
	{
		// The room, all the game's own: a farmhouse hall (the interior kit's wall sections, one with its hearth, and the
		// end with its windowed gable) run along the y axis behind and round the press, noble bookcases down the walls and
		// along the gable, filled with the game's books standing on their shelves. Lab space: z up, the press at the
		// origin, the cameras on the +y side (they reach x 217, y 432), the bench at x -87.
		Scene::Id AddProp(const char* model, V at, Q q, bool shadow = false)
		{
			const Scene::Id id = Scene::Add(model);
			if (id < 0) { logger::warn("room: couldn't load {}", model); return id; }
			Scene::Place(id, at, q);
			auto& lk = Scene::LookOf(id); lk.occludes = false; lk.shadow = shadow;
			return id;
		}
		void BuildRoom()
		{
			// the hall: the kit's sections are 256 long (their x), 520 wide (their y, walls at +-260); turned so their x
			// runs along -y. The end (its gable wall's inside face at its x -128) closes the hall at y -600.
			// The hall sits 45 to the right of the press's middle and its joints (where the kit's posts stand) fall clear of
			// the cameras: they reach x 217 at y 432, the posts at x 265 and y 384 to 403.
			const double yaw = -PI / 2, HX0 = 45;   // a section's x to the scene's -y, its y to the scene's x
			AddProp("Architecture\\Farmhouse\\Interior\\FarmIntEnd02.nif", { HX0, -768, 0 }, RotZL(yaw));
			const double secs[4] = { -256, 0, 256, 512 };
			for (int k = 0; k < 4; ++k)
				AddProp(k == 0 ? "Architecture\\Farmhouse\\Interior\\FarmIntWallHearth01.nif" : "Architecture\\Farmhouse\\Interior\\FarmIntWall01.nif", { HX0, secs[k], 0 }, RotZL(yaw));
			// bookcases (NobleShelf02: 82 wide, its back at its y 18, its front facing its -y; shelves at 15.5, 61, 103.7, 146.4)
			struct Case { double x, y, yaw; };
			std::vector<Case> cases;
			for (double y = -340; y <= 520; y += 86) cases.push_back({ HX0 - 208, y, PI / 2 });       // down the left wall, facing in
			for (double y = 100; y <= 300; y += 86) cases.push_back({ HX0 + 208, y, -PI / 2 });       // the right wall, clear of the hearth and the cameras
			for (double x = -172; x <= 172; x += 86) cases.push_back({ HX0 + x, -622, PI });           // along the gable
			// books: the game's own, stood up with their spines out (a book lies with its spine at its -x, height along
			// its y, 4 thick along its z: turned so its -x faces out of the case, its y up, its z along the shelf)
			static const char* kBooks[] = { "Clutter\\Books\\BasicBook01.nif", "Clutter\\Books\\BasicBook03.nif", "Clutter\\Books\\BasicBook04.nif",
				"Clutter\\Books\\BasicBook05.nif", "Clutter\\Books\\BasicBook06.nif", "Clutter\\Books\\BasicBook07.nif", "Clutter\\Books\\BasicBook03a.nif",
				"Clutter\\Books\\BasicBook04a.nif", "Clutter\\Books\\BasicBook05a.nif", "Clutter\\Books\\BasicBook06a.nif", "Clutter\\Books\\BasicBook07a.nif",
				"Clutter\\Books\\BookSkyrim.nif" };
			const Q standUp{ .5, .5, .5, .5 };   // its x to the case's +y (into the case), its y up, its z along the shelf
			std::mt19937 rng(1234);
			std::uniform_real_distribution<double> u(0, 1);
			int nBooks = 0;
			for (const auto& c : cases) {
				AddProp("Furniture\\Noble\\NobleShelf02.nif", { c.x, c.y, 0 }, RotZL(c.yaw));
				const Q qc = RotZL(c.yaw);
				for (const double shelf : { 15.5, 61.0, 103.7, 146.4 }) {
					if (u(rng) < .12) continue;   // now and then an empty shelf
					double sx = -32.5 + u(rng) * 4;
					while (sx < 30) {
						if (u(rng) < .08) { sx += 6 + u(rng) * 8; continue; }   // a gap
						const double t = 4.1 + u(rng) * .3;
						const V local{ sx + t / 2, 3.2 - u(rng) * 1.5, shelf + 11.75 };
						AddProp(kBooks[static_cast<std::size_t>(u(rng) * 12) % 12], V{ c.x, c.y, 0 } + qc.Rotate(local), qc * standUp);
						sx += t + u(rng) * .4; ++nBooks;
					}
				}
			}
			logger::info("room: {} bookcases, {} books", cases.size(), nBooks);
		}
	}

	// ---------------------------------------------------------------- outside
	void Start(int book, int copies, int pages)
	{
		if (g_running) return;
		auto& st = GetState();
		if (book < 0 || book >= (int)st.lib.size()) return;
		g_book = book; g_copies = std::max(1, copies); g_pages = std::max(1, pages);
		ReadWords(st.lib[book].title, st.lib[book].text);
		g_scores.clear(); g_timers.clear(); g_tweens.clear(); g_t = 0; g_formeDrawn = -1;   // (the run's clock starts again: so does the ink's redraw)
		 g_sheet = 0; g_paperSum = g_pullSum = 0;
		g_resultUp = false; g_confirm = false; g_finishClicked = false; g_doneClicked = false;
		{ std::lock_guard lk(g_hudMtx); g_hud = Hud{}; }
		bedTarget = carX = tympanA = frisketA = pullP = drumA = 0; sheetShown = sheetPrinted = false;
		Scene::Open();
		auto add = [](const char* m) { return Scene::Add(std::string("Hearthquill\\Lab\\") + m + ".nif"); };
		idFloor = -1; idFrame = add("PressFrame"); idScrew = add("PressScrew"); idLever = add("PressLever"); idPlaten = add("PressPlaten");
		idCarriage = add("PressCarriage"); idTympan = add("PressTympan"); idFrisket = add("PressFrisket"); idForme = add("Forme");
		idSheet = add("Sheet"); idSheetP = add("SheetPrinted"); idRoller = add("Roller"); idDrum = add("RollerDrum");
		{ auto& lk = Scene::LookOf(idForme); lk.tint[0] = lk.tint[1] = lk.tint[2] = .55f; }   // (as the paper: the key light burns it out)
		for (Scene::Id id : { idSheet, idSheetP }) {   // pale paper under the key light burnt out to white and the ink to grey:
			auto& lk = Scene::LookOf(id);              // toned down to parchment, so the ink reads black on it
			lk.tint[0] = .42f; lk.tint[1] = .40f; lk.tint[2] = .37f;
		}
		idAwl = add("Awl"); idNeedle = add("Needle"); idBrush = add("Brush"); idBlock = add("Block"); idHide = add("Hide");
		idBack = add("CoverBack"); idSpine = add("CoverSpine"); idFront = add("CoverFront");
		idBackP = add("CoverBackPasted"); idSpineP = add("CoverSpinePasted"); idFrontP = add("CoverFrontPasted");
		for (int k = 0; k < 5; ++k) { idMark[k] = add(("Mark" + std::to_string(k + 1)).c_str()); idHole[k] = add(("Hole" + std::to_string(k + 1)).c_str()); }
		for (int k = 2; k <= 5; ++k) idSew[k] = add(("Sew" + std::to_string(k)).c_str());
		idShears = add("ShearsA"); idShearsB = add("ShearsB");   // the game's embalming scissors (RuinsScissor01), its halves apart to open and close
		const auto& b = st.lib[book];
		idBook = Scene::Add(pool::CoverModel(b.cover, b.dye));
		for (Scene::Id id : { idSheet, idSheetP, idRoller, idDrum, idAwl, idNeedle, idBrush, idBlock, idHide, idBack, idSpine, idFront, idBackP, idSpineP, idFrontP, idShears, idShearsB, idBook }) Scene::Hide(id, true);
		for (int k = 0; k < 5; ++k) { Scene::Hide(idMark[k], true); Scene::Hide(idHole[k], true); }
		for (int k = 2; k <= 5; ++k) Scene::Hide(idSew[k], true);
		Render3D::Frame place;
		place.own = true;
		TimeLight(place);
		BuildRoom();
		Scene::SetPlace(place);
		Scene::SetShadowBox({ 20, 0, 60 }, 260, 160);
		View("idle");
		g_running = true;
		DrawForme(true);
		StartStep(0);
	}

	bool Running() { return g_running; }

	void Input(float x, float y, bool down) { std::lock_guard lk(g_inMtx); g_in = { x, y, down }; }

	// ---------------------------------------------------------------- the interface: Hearthenchant's and Hearthedging's
	namespace
	{
		const overlay::RunFonts* F = nullptr;
		float S(float px) { return px * overlay::UiScale(); }
		constexpr ImU32 kInkC = IM_COL32(235, 229, 214, 255), kDimC = IM_COL32(166, 159, 143, 255), kEmber = IM_COL32(255, 179, 90, 255);
		constexpr ImU32 kOk = IM_COL32(159, 211, 138, 255), kBad = IM_COL32(255, 122, 92, 255), kLegend = IM_COL32(232, 207, 122, 255);
		ImU32 Alpha(ImU32 c, float a) { const int al = (int)(((c >> IM_COL32_A_SHIFT) & 0xFF) * std::clamp(a, 0.f, 1.f)); return (c & ~IM_COL32_A_MASK) | ((ImU32)al << IM_COL32_A_SHIFT); }
		float TW(ImFont* f, const std::string& s) { return f->CalcTextSizeA(f->FontSize, FLT_MAX, 0.f, s.c_str()).x; }
		// capitals for the HUD's titles: a-z only - toupper on the bytes of a UTF-8 letter (the C library going by the game's
		// code page, a Chinese system's 936) mangled Chinese titles into ????
		std::string Upper(std::string s) { for (auto& c : s) if (c >= 'a' && c <= 'z') c = (char)(c - 32); return s; }
		float Measure(ImFont* f, const std::string& s, float track) { return TW(f, s) + (s.empty() ? 0 : (s.size() - 1) * track * f->FontSize); }
		void Tracked(ImDrawList* dl, ImFont* f, ImVec2 p, ImU32 c, const std::string& s, float track)
		{
			for (char ch : s) {
				const char b[2] = { ch, 0 };
				dl->AddText(f, f->FontSize, ImVec2(p.x, p.y + S(2)), IM_COL32(0, 0, 0, 150), b);
				dl->AddText(f, f->FontSize, p, c, b);
				p.x += TW(f, b) + track * f->FontSize;
			}
		}
		// a black band that fades at its ends, hairlines above and below that fade too
		void Band(ImDrawList* dl, ImVec2 a, ImVec2 b)
		{
			const float w = b.x - a.x, e = w * .18f;
			const ImU32 c0 = IM_COL32(0, 0, 0, 0), c1 = IM_COL32(0, 0, 0, 204);
			dl->AddRectFilledMultiColor(a, ImVec2(a.x + e, b.y), c0, c1, c1, c0);
			dl->AddRectFilled(ImVec2(a.x + e, a.y), ImVec2(b.x - e, b.y), c1);
			dl->AddRectFilledMultiColor(ImVec2(b.x - e, a.y), b, c1, c0, c0, c1);
			const ImU32 l0 = IM_COL32(235, 229, 214, 0), l1 = IM_COL32(235, 229, 214, 153);
			const float x0 = a.x + w * .12f, x1 = b.x - w * .12f, xm = (x0 + x1) * .5f, h = std::max(1.f, overlay::UiScale());
			for (const float y : { a.y, b.y - h }) {
				dl->AddRectFilledMultiColor(ImVec2(x0, y), ImVec2(xm, y + h), l0, l1, l1, l0);
				dl->AddRectFilledMultiColor(ImVec2(xm, y), ImVec2(x1, y + h), l1, l0, l0, l1);
			}
		}
		void ShText(ImDrawList* dl, ImFont* f, ImVec2 p, ImU32 c, const std::string& s)
		{
			dl->AddText(f, f->FontSize, ImVec2(p.x, p.y + S(2)), IM_COL32(0, 0, 0, (int)(170 * ((c >> 24) & 255) / 255)), s.c_str());
			dl->AddText(f, f->FontSize, p, c, s.c_str());
		}
		// a line with <b>...</b> runs in a colour of its own, centred
		void RichC(ImDrawList* dl, ImFont* f, float cx, float y, ImU32 c, ImU32 em, const std::string& s, bool shadow = true)
		{
			std::vector<std::pair<std::string, ImU32>> runs; std::string buf; ImU32 cur = c;
			for (std::size_t i = 0; i < s.size();) {
				if (s.compare(i, 3, "<b>") == 0) { runs.push_back({ buf, cur }); buf.clear(); cur = em; i += 3; }
				else if (s.compare(i, 4, "</b>") == 0) { runs.push_back({ buf, cur }); buf.clear(); cur = c; i += 4; }
				else buf += s[i++];
			}
			runs.push_back({ buf, cur });
			float w = 0; for (auto& r : runs) w += TW(f, r.first);
			float x = cx - w * .5f;
			for (auto& [t, col] : runs) { if (shadow) ShText(dl, f, ImVec2(x, y), col, t); else dl->AddText(f, f->FontSize, ImVec2(x, y), col, t.c_str()); x += TW(f, t); }
		}
		// a bar: its label and value above, a thin track
		void Bar(ImDrawList* dl, float x, float y, float w, const std::string& label, double v, ImU32 fill, float a = 1.f, bool shown = true)
		{
			ImFont* f = F->g15;
			dl->AddText(f, f->FontSize, ImVec2(x, y), Alpha(kDimC, a), label.c_str());
			const std::string pv = shown ? std::to_string((int)std::round(std::clamp(v, 0.0, 1.0) * 100)) + "%" : "\xE2\x80\x93";
			dl->AddText(f, f->FontSize, ImVec2(x + w - TW(f, pv), y), Alpha(kInkC, a), pv.c_str());
			const float ty = y + f->FontSize * 1.45f, th = S(8);
			dl->AddRectFilled(ImVec2(x, ty), ImVec2(x + w, ty + th), IM_COL32(255, 255, 255, (int)(18 * a)));
			if (shown && v > .002) dl->AddRectFilled(ImVec2(x, ty), ImVec2(x + w * (float)std::clamp(v, 0.0, 1.0), ty + th), Alpha(fill, a));
			dl->AddRect(ImVec2(x - 1, ty - 1), ImVec2(x + w + 1, ty + th + 1), IM_COL32(255, 255, 255, (int)(31 * a)));
		}
		void Pip(ImDrawList* dl, ImVec2 c, float r, ImU32 col, bool fill, bool dotIn = false)
		{
			const ImVec2 p[4] = { ImVec2(c.x, c.y - r), ImVec2(c.x + r, c.y), ImVec2(c.x, c.y + r), ImVec2(c.x - r, c.y) };
			if (fill) dl->AddQuadFilled(p[0], p[1], p[2], p[3], col); else dl->AddQuad(p[0], p[1], p[2], p[3], col, std::max(1.f, S(1.4f)));
			if (dotIn) dl->AddQuadFilled(ImVec2(c.x, c.y - r * .45f), ImVec2(c.x + r * .45f, c.y), ImVec2(c.x, c.y + r * .45f), ImVec2(c.x - r * .45f, c.y), col);
		}
		void Ornament(ImDrawList* dl, float cx, float y, float w)
		{
			const ImU32 c0 = IM_COL32(235, 229, 214, 0), c1 = IM_COL32(235, 229, 214, 178);
			const float h = std::max(1.f, overlay::UiScale());
			dl->AddRectFilledMultiColor(ImVec2(cx - w * .5f, y), ImVec2(cx, y + h), c0, c1, c1, c0);
			dl->AddRectFilledMultiColor(ImVec2(cx, y), ImVec2(cx + w * .5f, y + h), c1, c0, c0, c1);
			const float r = S(5.6f);
			dl->AddQuadFilled(ImVec2(cx, y - r), ImVec2(cx + r, y), ImVec2(cx, y + r), ImVec2(cx - r, y), IM_COL32(0, 0, 0, 255));
			dl->AddQuad(ImVec2(cx, y - r), ImVec2(cx + r, y), ImVec2(cx, y + r), ImVec2(cx - r, y), kInkC, h);
		}
		// an invisible window over a band, so its buttons take the mouse
		bool BeginArea(const char* id, ImVec2 pos, ImVec2 size)
		{
			ImGui::SetNextWindowPos(pos); ImGui::SetNextWindowSize(size); ImGui::SetNextWindowBgAlpha(0);
			ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0); ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
			const bool r = ImGui::Begin(id, nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoBackground);
			ImGui::PopStyleVar(2);
			return r;
		}
		// a button: dark with a hairline border; the main one ember-brown
		float ButtonW(const std::string& l) { return std::max(S(170), TW(F->g19, l) + S(28)); }
		bool Button(const char* id, const std::string& l, float x, float y, bool main)
		{
			ImFont* f = F->g19;
			const float w = ButtonW(l), h = S(46);
			auto* dl = ImGui::GetWindowDrawList();
			ImGui::SetCursorScreenPos(ImVec2(x, y));
			const bool r = ImGui::InvisibleButton(id, ImVec2(w, h));
			const bool hov = ImGui::IsItemHovered();
			if (main) {
				dl->AddRectFilledMultiColor(ImVec2(x, y), ImVec2(x + w, y + h), IM_COL32(58, 36, 20, 255), IM_COL32(58, 36, 20, 255), IM_COL32(34, 21, 12, 255), IM_COL32(34, 21, 12, 255));
				dl->AddRect(ImVec2(x, y), ImVec2(x + w, y + h), hov ? IM_COL32(220, 160, 100, 255) : IM_COL32(168, 112, 60, 255), S(2));
			} else {
				dl->AddRectFilled(ImVec2(x, y), ImVec2(x + w, y + h), IM_COL32(10, 9, 8, 168), S(2));
				dl->AddRect(ImVec2(x, y), ImVec2(x + w, y + h), hov ? IM_COL32(235, 229, 214, 153) : IM_COL32(235, 229, 214, 71), S(2));
			}
			dl->AddText(f, f->FontSize, ImVec2(x + (w - TW(f, l)) * .5f, y + (h - f->FontSize) * .5f), kInkC, l.c_str());
			return r;
		}
		int Buttons(const char* id, const std::vector<std::pair<std::string, bool>>& bs, float cx, float y)
		{
			float total = 0; for (auto& [t, m] : bs) total += ButtonW(t) + S(12);
			float x = cx - (total - S(12)) * .5f; int hit = -1;
			ImGui::PushID(id);
			for (std::size_t i = 0; i < bs.size(); ++i) {
				ImGui::PushID((int)i);
				if (Button("b", bs[i].first, x, y, bs[i].second)) hit = (int)i;
				ImGui::PopID();
				x += ButtonW(bs[i].first) + S(12);
			}
			ImGui::PopID();
			return hit;
		}
		void Cursor()
		{
			auto& io = ImGui::GetIO(); auto* dl = ImGui::GetForegroundDrawList();
			const ImVec2 m = io.MousePos; const float s = S(1);
			const ImVec2 p[7] = { { m.x, m.y }, { m.x, m.y + 22 * s }, { m.x + 5.5f * s, m.y + 17 * s }, { m.x + 9.5f * s, m.y + 25 * s }, { m.x + 12.5f * s, m.y + 23.5f * s }, { m.x + 8.5f * s, m.y + 15.5f * s }, { m.x + 15.5f * s, m.y + 15.5f * s } };
			dl->AddTriangleFilled(p[0], p[1], p[6], IM_COL32(241, 238, 232, 245));
			dl->AddQuadFilled(p[2], p[3], p[4], p[5], IM_COL32(241, 238, 232, 245));
			dl->AddPolyline(p, 7, IM_COL32(20, 16, 12, 255), ImDrawFlags_Closed, 1.4f * s);
		}
		void Crosshair()
		{
			auto* dl = ImGui::GetForegroundDrawList();
			const ImVec2 c = ImGui::GetIO().MousePos; const float r = S(9), g = S(3);
			for (const ImU32 col : { IM_COL32(0, 0, 0, 150), IM_COL32(241, 238, 232, 230) }) {
				const float th = col == IM_COL32(0, 0, 0, 150) ? S(3.2f) : S(1.4f);
				dl->AddLine(ImVec2(c.x - r, c.y), ImVec2(c.x - g, c.y), col, th); dl->AddLine(ImVec2(c.x + g, c.y), ImVec2(c.x + r, c.y), col, th);
				dl->AddLine(ImVec2(c.x, c.y - r), ImVec2(c.x, c.y - g), col, th); dl->AddLine(ImVec2(c.x, c.y + g), ImVec2(c.x, c.y + r), col, th);
			}
		}

		// ---- over the scene: where the next hole goes, pencilled on the paper as a binder marks it (a small cross, lying
		// on the page), and the needle's string
		void Mark(ImDrawList* dl, const V& at, double)
		{
			auto line = [&](V a, V b) {
				float ax, ay, bx, by;
				if (!Scene::Project(a, ax, ay) || !Scene::Project(b, bx, by)) return;
				dl->AddLine({ ax, ay }, { bx, by }, IM_COL32(58, 54, 50, 190), S(1.5f));   // graphite: grey, not quite black
			};
			const double r = .55;
			line(at + V{ -r, -r * .15, .03 }, at + V{ r, r * .15, .03 });   // (drawn by hand: not quite square)
			line(at + V{ r * .1, -r, .03 }, at + V{ -r * .1, r, .03 });
		}
		void Thread(ImDrawList* dl, const V& eye, const V& anchor, bool tail)
		{
			std::vector<ImVec2> P;
			const double sag = tail ? 0 : std::min(3.0, (eye - anchor).Length() * .08);
			for (int i = 0; i <= 24; ++i) {
				const double u = i / 24.0;
				V p = eye + (anchor - eye) * u;
				p.z -= std::sin(u * PI) * sag;
				if (tail) p.x += std::sin(u * PI * 1.5) * .6;
				float x, y; if (!Scene::Project(p, x, y)) return; P.push_back({ x, y });
			}
			dl->AddPolyline(P.data(), (int)P.size(), IM_COL32(40, 28, 16, 160), 0, S(3.2f));
			dl->AddPolyline(P.data(), (int)P.size(), IM_COL32(0xd8, 0xc0, 0x92, 255), 0, S(1.8f));
		}

		// ---- up top: the step, its meter, the running word, the four steps' marks
		void Gauge(const Hud& h, float W)
		{
			auto* dl = ImGui::GetBackgroundDrawList();
			const std::string t = Upper(h.title);
			std::string sub = h.label.empty() ? (h.sheet.empty() ? hq::tr::F("Step %d of 4", h.step + 1) : h.sheet) : h.label;
			if (!h.label.empty() && !h.sheet.empty()) sub = h.sheet + " \xC2\xB7 " + h.label;
			const ImU32 sc = h.labelKind == 1 ? kOk : h.labelKind == 2 ? kBad : kDimC;
			ImFont* ft = F->g30; ImFont* fs = F->g17;
			const float w = std::min(S(520), W * .9f), x0 = W * .5f - w * .5f, y0 = S(56);
			const float th = S(12), trackH = h.meter ? th + S(12) + S(6) : 0;
			const float hgt = S(8) + ft->FontSize * 1.05f + S(8) + trackH + fs->FontSize * 1.45f + S(10);
			Band(dl, ImVec2(x0, y0), ImVec2(x0 + w, y0 + hgt));
			float y = y0 + S(8);
			Tracked(dl, ft, ImVec2(W * .5f - Measure(ft, t, .09f) * .5f, y), kInkC, t, .09f);
			y += ft->FontSize * 1.05f + S(8);
			if (h.meter) {
				const float tx0 = x0 + S(26), tx1 = x0 + w - S(26);
				y += S(6);
				dl->AddRectFilled(ImVec2(tx0, y), ImVec2(tx1, y + th), IM_COL32(0, 0, 0, 140));
				if (h.z1 > h.z0) dl->AddRectFilled(ImVec2(tx0 + (tx1 - tx0) * h.z0, y), ImVec2(tx0 + (tx1 - tx0) * h.z1, y + th), IM_COL32(216, 180, 106, 170));
				else dl->AddRectFilled(ImVec2(tx0, y), ImVec2(tx0 + (tx1 - tx0) * std::clamp(h.n, 0.f, 1.f), y + th), IM_COL32(159, 211, 138, 140));
				if (h.redEnd) dl->AddRectFilled(ImVec2(tx0 + (tx1 - tx0) * .95f, y), ImVec2(tx1, y + th), IM_COL32(160, 69, 58, 200));
				dl->AddRect(ImVec2(tx0 - 1, y - 1), ImVec2(tx1 + 1, y + th + 1), IM_COL32(255, 255, 255, 51));
				const float nx = tx0 + (tx1 - tx0) * std::clamp(h.n, 0.f, 1.f);
				dl->AddRectFilled(ImVec2(nx - S(3), y - S(6) - 1), ImVec2(nx + S(3), y + th + S(6) + 1), IM_COL32(0, 0, 0, 102));
				dl->AddRectFilled(ImVec2(nx - S(2), y - S(6)), ImVec2(nx + S(2), y + th + S(6)), IM_COL32(255, 255, 255, 255));
				y += th + S(6) + S(2);
			}
			// the running word, and the four steps' marks after it
			const float pipW = S(14) * 4 + S(12), sw = TW(fs, sub) + pipW, sx = W * .5f - sw * .5f;
			dl->AddText(fs, fs->FontSize, ImVec2(sx, y), sc, sub.c_str());
			float px = sx + TW(fs, sub) + S(12) + S(5);
			const float py = y + fs->FontSize * .55f;
			for (int i = 0; i < 4; ++i) {
				if (i < h.done) {
					const double v = h.scores[i];
					const ImU32 c = v >= 80 ? kLegend : v >= 50 ? kOk : kBad;
					Pip(dl, ImVec2(px, py), S(5), c, v >= 80, v < 80);
				} else Pip(dl, ImVec2(px, py), S(5), i == h.step ? kInkC : kDimC, false);
				px += S(14);
			}
		}

		// ---- along the bottom: the hint and the four steps' scores
		float PanelH() { return S(12) + F->g18->FontSize * 1.5f + S(8) + F->g15->FontSize * 1.45f + S(8) + S(16); }
		void Panel(const Hud& h, float W, float H)
		{
			auto* dl = ImGui::GetBackgroundDrawList();
			ImFont* fh = F->g18;
			const float barW = std::min(S(190), W * .2f), gap = std::clamp(W * .03f, S(12), S(34));
			const float y0 = H - PanelH();
			Band(dl, ImVec2(0, y0), ImVec2(W, H));
			RichC(dl, fh, W * .5f, y0 + S(12) + (fh->FontSize * 1.5f - fh->FontSize) * .5f, kInkC, kEmber, h.hint);
			const float y = y0 + S(12) + fh->FontSize * 1.5f + S(8);
			float x = W * .5f - (barW * 4 + gap * 3) * .5f;
			const char* names[4] = { T("INK"), T("PAPER"), T("PRESS"), T("BINDING") };
			const ImU32 cols[4] = { kInkC, kLegend, kEmber, kOk };
			for (int i = 0; i < 4; ++i) { Bar(dl, x, y, barW, names[i], h.scores[i] / 100, cols[i], i <= h.step || i < h.done ? 1.f : .55f, i < h.done); x += barW + gap; }
		}

		// ---- bottom right: what does what
		void Keys(const Hud& h, float W, float H)
		{
			std::vector<std::pair<std::string, std::string>> k;
			if (h.step == 0) { k.push_back({ T("Roll the ink"), T("Hold + drag") }); if (h.showDone) k.push_back({ T("Done"), T("Enter") }); }
			else if (h.step == 1) k.push_back({ T("Lay the sheet"), T("Drag") });
			else if (h.step == 2) { k.push_back({ T("Haul the bar"), T("Hold + drag right") }); k.push_back({ T("Set the pull"), T("Let go") }); }
			else {
				const auto& p = h.bindPhase;
				if (p == "punch") k.push_back({ T("Punch a hole"), T("Hold + push down") });
				else if (p == "sew") k.push_back({ T("Sew a stitch"), T("Click the hole") });
				else if (p == "cut") k.push_back({ T("Cut"), T("Hold + drag") });
				else if (p == "glue") k.push_back({ T("Paste"), T("Hold + brush") });
				else if (p == "place") k.push_back({ T("Set the book"), T("Drag") });
				else if (p == "fold") k.push_back({ T("Fold the leather"), T("Drag left") });
			}
			k.push_back({ T("Stop"), T("Esc") });
			auto* dl = ImGui::GetForegroundDrawList();
			ImFont* ft = F->g15; ImFont* fk = F->g13;
			const float kh = fk->FontSize + S(4), lh = kh + S(6);
			float y = H - PanelH() - S(18) - lh * k.size();
			for (const auto& [what, key] : k) {
				const float kw = std::max(S(26), TW(fk, key) + S(14)), x1 = W - S(18), kx = x1 - kw;
				dl->AddRectFilled(ImVec2(kx, y), ImVec2(x1, y + kh), IM_COL32(0, 0, 0, 115), S(3));
				dl->AddRect(ImVec2(kx, y), ImVec2(x1, y + kh), IM_COL32(235, 229, 214, 140), S(3));
				dl->AddText(fk, fk->FontSize, ImVec2(kx + (kw - TW(fk, key)) * .5f, y + (kh - fk->FontSize) * .5f), IM_COL32(255, 255, 255, 255), key.c_str());
				ShText(dl, ft, ImVec2(kx - S(8) - TW(ft, what), y + (kh - ft->FontSize) * .5f), kDimC, what);
				y += lh;
			}
		}

		void ConfirmBox(float W, float H)
		{
			ImGui::GetBackgroundDrawList()->AddRectFilled(ImVec2(0, 0), ImVec2(W, H), IM_COL32(0, 0, 0, 90));
			const float h = S(170), y0 = H * .42f - h * .5f;
			BeginArea("##hqconfirm", ImVec2(0, y0), ImVec2(W, h));
			auto* dl = ImGui::GetWindowDrawList();
			Band(dl, ImVec2(0, y0), ImVec2(W, y0 + h));
			RichC(dl, F->g21, W * .5f, y0 + S(36), kInkC, kEmber, T("Stop the print run? <b>Nothing is used up.</b>"));
			switch (Buttons("confirm", { { T("Stop"), false }, { T("Keep going"), true } }, W * .5f, y0 + S(92))) {
			case 0: g_confirm = false; SKSE::GetTaskInterface()->AddTask([] { Abort(); }); break;
			case 1: g_confirm = false; break;
			default: break;
			}
			ImGui::End();
		}

		// ---- the result card
		double g_cardAt = -1;
		void ResultCard(const Hud& h, float W, float H)
		{
			const double now = ImGui::GetTime();
			if (g_cardAt < 0) g_cardAt = now;
			const float a = (float)std::clamp((now - g_cardAt) / .6, 0.0, 1.0), rise = S(18) * (1 - a);
			const float rowH = F->g15->FontSize * 1.45f + S(8) + S(8);
			const float hgt = S(28) + F->g18->FontSize * 1.45f + F->g46->FontSize * 1.05f + S(24) + F->g18->FontSize * 1.45f + S(6) + F->g15->FontSize + S(10) + S(12) +
			                  F->g16->FontSize * 1.45f + S(14) + rowH * 2 + S(18) + S(46) + S(30);
			const float y0 = H * .5f - hgt * .5f + rise;
			BeginArea("##hqres", ImVec2(0, y0), ImVec2(W, hgt));
			auto* dl = ImGui::GetWindowDrawList();
			Band(dl, ImVec2(0, y0), ImVec2(W, y0 + hgt));
			float y = y0 + S(28);
			RichC(dl, F->g18, W * .5f, y, Alpha(kDimC, a), Alpha(kDimC, a), T("Printed by hand"), false);
			y += F->g18->FontSize * 1.45f;
			{
				const std::string tt = Upper(h.resTitle), q = " (" + h.resGrade + ")";
				const float w = Measure(F->g46, tt, .09f) + TW(F->g46, q), x = W * .5f - w * .5f;
				Tracked(dl, F->g46, ImVec2(x, y), Alpha(kInkC, a), tt, .09f);
				dl->AddText(F->g46, F->g46->FontSize, ImVec2(x + Measure(F->g46, tt, .09f), y), Alpha(IM_COL32(255, 255, 255, 255), a), q.c_str());
			}
			y += F->g46->FontSize * 1.05f + S(12);
			Ornament(dl, W * .5f, y, std::min(S(520), W * .8f));
			y += S(12);
			RichC(dl, F->g18, W * .5f, y, Alpha(kDimC, a), Alpha(kInkC, a), h.resLine, false);
			y += F->g18->FontSize * 1.45f + S(6);
			{   // the ladder
				const char* names[3] = { T("Smudged \xE2\x88\x92" "15%"), T("Good"), T("Fine +10%") };
				float tw = 0; for (auto* n : names) tw += TW(F->g15, n) + S(18) + S(4);
				float x = W * .5f - (tw - S(4)) * .5f;
				for (int i = 0; i < 3; ++i) {
					const float bw = TW(F->g15, names[i]) + S(18), bh = F->g15->FontSize + S(4);
					const bool hit = i == h.resGradeIdx;
					if (hit) dl->AddRectFilled(ImVec2(x, y), ImVec2(x + bw, y + bh), IM_COL32(255, 179, 90, (int)(36 * a)));
					dl->AddRect(ImVec2(x, y), ImVec2(x + bw, y + bh), hit ? Alpha(kEmber, a) : IM_COL32(255, 255, 255, (int)(31 * a)));
					dl->AddText(F->g15, F->g15->FontSize, ImVec2(x + S(9), y + S(2)), hit ? Alpha(IM_COL32(255, 255, 255, 255), a) : Alpha(kDimC, a), names[i]);
					x += bw + S(4);
				}
			}
			y += F->g15->FontSize + S(10) + S(12);
			RichC(dl, F->g16, W * .5f, y, Alpha(IM_COL32(235, 229, 214, 204), a), Alpha(IM_COL32(255, 255, 255, 255), a),
				hq::tr::F("Average <b>%d</b> \xC2\xB7 85 Fine (no step under 70) \xC2\xB7 under 50 (or Ink under 25) Smudged", (int)std::round(h.resAvg)), false);
			y += F->g16->FontSize * 1.45f + S(14);
			{
				const char* names[4] = { T("Inked"), T("Paper laid"), T("Pressed"), T("Bound") };
				const ImU32 cols[4] = { kInkC, kLegend, kEmber, kOk };
				const float cw = std::min(S(240), (W * .9f - S(30)) * .5f), gx = W * .5f - (cw * 2 + S(30)) * .5f;
				for (int i = 0; i < 4; ++i) Bar(dl, gx + (i % 2) * (cw + S(30)), y + (i / 2) * rowH, cw, names[i], h.scores[i] / 100 * a, cols[i], a);
				y += rowH * 2 + S(18) - S(8);
			}
			if (Buttons("res", { { T("Finished"), true } }, W * .5f, y) >= 0) g_finishClicked = true;
			ImGui::End();
		}
	}

	void DrawHud()
	{
		Hud h; { std::lock_guard lk(g_hudMtx); h = g_hud; }
		F = &overlay::GetRunFonts();
		auto& io = ImGui::GetIO();
		io.MouseDrawCursor = false;
		const float W = io.DisplaySize.x, H = io.DisplaySize.y;
		if (h.result) {
			ResultCard(h, W, H);
			if (ImGui::IsKeyPressed(ImGuiKey_Escape) || ImGui::IsKeyPressed(ImGuiKey_Enter)) g_finishClicked = true;
			Cursor();
			return;
		}
		g_cardAt = -1;
		auto* bg = ImGui::GetBackgroundDrawList();
		if (h.mark) Mark(bg, h.markAt, ImGui::GetTime());
		if (h.thread) Thread(bg, h.eye, h.anchor, h.tail);
		Gauge(h, W);
		Panel(h, W, H);
		Keys(h, W, H);
		bool overButton = false;
		if (h.showDone && !g_confirm) {   // inking: Done, over the panel
			const float bw = ButtonW(T("Done")), by = H - PanelH() - S(46) - S(18);
			BeginArea("##hqdone", ImVec2(W * .5f - bw * .5f, by), ImVec2(bw, S(46)));
			if (Button("done", T("Done"), W * .5f - bw * .5f, by, true)) g_doneClicked = true;
			overButton = ImGui::IsWindowHovered();
			ImGui::End();
			if (ImGui::IsKeyPressed(ImGuiKey_Enter)) g_doneClicked = true;
		}
		if (g_confirm) {
			ConfirmBox(W, H);
			if (ImGui::IsKeyPressed(ImGuiKey_Escape)) g_confirm = false;
			Cursor();
			return;
		}
		if (ImGui::IsKeyPressed(ImGuiKey_Escape)) g_confirm = true;
		if (overButton) Cursor(); else Crosshair();
	}
}

// The scene's menu ticks the run every frame (main thread) and aborts it if the menu goes away.
namespace Grind
{
	void Tick(float a_dt)
	{
		using namespace hq::print;
		if (!g_running) return;
		const double dt = std::clamp((double)a_dt, 0.0, .1);
		g_t += dt;
		for (std::size_t i = 0; i < g_timers.size();) {
			if (g_timers[i].first <= g_t) { auto f = std::move(g_timers[i].second); g_timers.erase(g_timers.begin() + i); f(); if (!g_running) return; }
			else ++i;
		}
		for (std::size_t i = 0; i < g_tweens.size();) {
			auto& tw = g_tweens[i];
			const double u = std::clamp((g_t - tw.t0) / tw.dur, 0.0, 1.0), e = u < .5 ? 2 * u * u : 1 - std::pow(-2 * u + 2, 2) / 2;
			*tw.v = tw.from + (tw.to - tw.from) * e;
			if (u >= 1) { auto then = std::move(tw.then); g_tweens.erase(g_tweens.begin() + i); if (then) then(); }
			else ++i;
		}
		if (g_resultUp) {   // the card is up: only its button
			if (g_finishClicked.exchange(false)) { g_resultUp = false; PutAway(); return; }
			PlacePress(dt);
			return;
		}
		if (g_confirm) { Audio::SetLoop("loop_roller", 0.f); Audio::SetLoop("loop_glue", 0.f); PlacePress(dt); return; }   // Esc asked: everything waits
		static bool s_was = false;
		In in; { std::lock_guard lk(g_inMtx); in = g_in; }
		const bool pressed = in.down && !s_was, released = !in.down && s_was;
		s_was = in.down;
		if (g_step == 0) { if (g_doneClicked.exchange(false)) InkDone(); else if (!ink.done) InkFrame(dt, in.down, pressed, released); else Audio::SetLoop("loop_roller", 0.f); }
		else if (g_step == 1) PaperFrame(dt, in.down, pressed, released);
		else if (g_step == 2) PullFrame(dt, in.x, in.down, pressed, released);
		else BindFrame(dt, in.y, in.down, pressed, released);
		// what the HUD draws over the scene: the next hole's pencil mark, the needle's string, the paste
		{
			std::lock_guard lk(g_hudMtx);
			auto& h = g_hud;
			h.mark = h.thread = h.tail = h.glue = false;
			h.bindPhase = g_step == 3 ? bd.phase : "";
			if (g_step == 3 && bd.phase == "punch") {   // (sewing needs none: the needle waits over the next hole)
				const int k = bd.next;
				if (k < 5) { h.mark = true; h.markAt = L(bd.holes[k][0], TOP(), bd.holes[k][1]); }
			}
			if (g_step == 3 && bd.phase == "sew") {
				h.thread = true;
				h.eye = L(bd.ndX, bd.ndY, bd.ndZ) + bd.ndQ.Rotate(V{ 0, 0, 5.5 });   // the eye: the needle's top end (it is 12 long, its middle at its origin)
				// the thread runs from the last hole stitched to the eye; going down through the next hole it runs along
				// the page into it (the eye through, the thread with it)
				if (bd.sewing && bd.ndY + 5.5 < TOP() + .3) h.eye = L(bd.holes[bd.sewHole][0], TOP(), bd.holes[bd.sewHole][1]);
				const int a = bd.sewing ? bd.sewHole - 1 : bd.si - 1;
				if (a >= 0) h.anchor = L(bd.holes[a][0], TOP(), bd.holes[a][1]);
				else { h.tail = true; h.anchor = L(bd.ndX + 1.5, bd.ndY - 2, bd.ndZ + 1); }
			}
			if (g_step == 3 && bd.phase == "punch" && !bd.pushing) h.meter = false;
			if (g_step == 3 && bd.phase == "sew") { h.meter = true; h.n = (float)bd.si / 5; h.z0 = h.z1 = 1; h.redEnd = false; }
			if (g_step == 3 && bd.phase == "cut") { h.meter = true; h.n = (float)std::min(1.0, CutCoverage()); h.z0 = h.z1 = 1; h.redEnd = false; }
			if (g_step == 3 && bd.phase == "glue") {
				int n = 0; for (char c : bd.glue) n += c;
				h.meter = true; h.n = (float)std::min(1.0, n / (24.0 * 12) / .92); h.z0 = h.z1 = 1; h.redEnd = false;
			}
			if (g_step == 3 && bd.phase == "fold") { h.meter = true; h.n = (float)bd.fold; h.z0 = h.z1 = 1; h.redEnd = false; }
			if (g_step == 3 && (bd.phase == "tied" || bd.phase == "place" || bd.phase == "pasted" || bd.phase == "cutdone" || bd.phase == "done")) h.meter = false;
		}
		// the type's live texture: made as the run starts, but on the session's first run the renderer isn't up yet then
		// (the mesh's own plain texture showed till the first click redrew it) - made as soon as it can be
		if (!g_formeTex && g_step == 0) DrawForme(false);
		for (auto it = g_oldTex.begin(); it != g_oldTex.end();) { if (--it->first <= 0) { it->second->Release(); it = g_oldTex.erase(it); } else ++it; }
		PlacePress(dt);
	}

	void Abort() { hq::print::Abort(); }
}
