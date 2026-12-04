#include "Print.h"

#include "BookPool.h"
#include "lab/Grind.h"
#include "Menu.h"
#include "Overlay.h"
#include "lab/Overlay.h"
#include "Rules.h"
#include "lab/Scene.h"
#include "State.h"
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
		struct Hud { std::string title, hint, label; int labelKind = 0; bool showDone = false, gauge = false; float p = 0; int step = 0; } g_hud;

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
		double sheetX = 0, sheetY = 0, sheetLift = 0; bool sheetShown = false, sheetPrinted = false;
		Scene::Id idFrame, idScrew, idLever, idPlaten, idCarriage, idTympan, idFrisket, idForme, idSheet, idSheetP, idFloor;
		Scene::Id idRoller, idDrum, idAwl, idNeedle, idBrush, idShears, idBlock, idHide, idBack, idSpine, idFront, idBackP, idSpineP, idFrontP, idBook;
		Scene::Id idMark[5], idHole[5], idSew[6];

		void Label(std::string s, int kind = 0) { std::lock_guard lk(g_hudMtx); g_hud.label = std::move(s); g_hud.labelKind = kind; }
		void View(const char* n)
		{
			static const std::map<std::string, std::pair<V, V>> views{
				{ "idle", { L(150, 190, -320), L(-40, 72, 0) } }, { "ink", { L(BEDX, 118, -60), L(BEDX, BEDTOP, 3) } },
				{ "paper", { L(100, 152, -60), L(150, 82, 0) } }, { "pull", { L(115, 128, -150), L(8, 82, 0) } },
				{ "bind", { L(TX + 12, Y0 + 44, TZ - 52), L(TX + 11, Y0 + 2, TZ - 14) } }, { "cut", { L(TX + 12, Y0 + 66, TZ - 50), L(TX + 12, Y0, TZ - 12) } },
				{ "cover", { L(TX + 12, Y0 + 72, TZ - 54), L(TX + 12, Y0, TZ - 1) } } };
			const auto& v = views.at(n);
			Scene::SetEye(v.first, v.second, 38.0f);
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
		constexpr int COLS = 22, ROWS = 11;
		float cov[COLS * ROWS]{};
		int   lens[ROWS];
		bool  InCell(int c, int r) { return c < lens[r]; }
		ID3D11ShaderResourceView* g_formeTex = nullptr;
		std::deque<std::pair<int, ID3D11ShaderResourceView*>> g_oldTex;   // let go a few frames later (frames in flight)
		double g_formeDrawn = -1;
		void DrawForme(bool clean)
		{
			constexpr int W = 512, H = 352;
			std::vector<std::uint8_t> px(W * H * 4);
			auto rect = [&](float x0, float y0, float w, float h, int r, int g, int b, float a) {
				for (int y = std::max(0, (int)y0); y < std::min(H, (int)(y0 + h)); ++y)
					for (int x = std::max(0, (int)x0); x < std::min(W, (int)(x0 + w)); ++x) {
						auto* p = &px[(y * W + x) * 4];
						p[0] = (std::uint8_t)(p[0] * (1 - a) + r * a); p[1] = (std::uint8_t)(p[1] * (1 - a) + g * a); p[2] = (std::uint8_t)(p[2] * (1 - a) + b * a); p[3] = 255;
					}
			};
			rect(0, 0, W, H, 0x57, 0x52, 0x4b, 1);
			const float cw = (float)W / COLS, rh = (float)H / ROWS;
			for (int r = 0; r < ROWS; ++r)
				for (int c = 0; c < COLS; ++c) {
					if (!InCell(c, r)) continue;
					const float v = clean ? 0 : std::min(1.f, cov[r * COLS + c]);
					const float px0 = (COLS - 1 - c) * cw, py0 = r * rh;   // mirrored like real type
					rect(px0 + 3, py0 + 7, cw - 6, rh - 14, (int)std::round(176 - 150 * v), (int)std::round(168 - 146 * v), (int)std::round(156 - 136 * v), 1);
					if (!clean && cov[r * COLS + c] > 2.6f) rect(px0 + 1, py0 + 4, cw - 2, rh - 8, 6, 3, 2, .85f);
				}
			if (auto* srv = Render3D::MakeTexture(W, H, px)) {
				if (g_formeTex) g_oldTex.push_back({ 4, g_formeTex });
				g_formeTex = srv;
				Scene::LookOf(idForme).skin = srv;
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
			const double ang = pullP * DEG(27);
			Scene::Place(idScrew, PIV_SCREW, RotZL(ang));
			Scene::Place(idLever, PIV_LEVER, RotZL(ang));
			Scene::Place(idPlaten, PIV_PLATEN - V{ 0, 0, std::min(1.0, pullP / .66) * 6.9 + std::max(0.0, pullP - .66) * 1.2 }, {});
			Scene::Place(idCarriage, car, {});
			Scene::Place(idTympan, tym, qT);
			Scene::Place(idFrisket, fri, qF);
			Scene::Place(idForme, car + V{ 0, 0, BEDTOP + .15 - 55.7 }, {});
			const V sp = car + V{ sheetX, sheetY, BEDTOP + .15 - 55.7 + .12 + sheetLift };
			Scene::Place(sheetPrinted ? idSheetP : idSheet, sp, {});
			Scene::Hide(idSheet, !sheetShown || sheetPrinted);
			Scene::Hide(idSheetP, !sheetShown || !sheetPrinted);
		}

		void NextStep(double score);

		// ================================================================ 1. ink the type (P3.ink)
		struct Ink { bool drag = false; double dx = 0, dz = 0; bool done = false; double rx = BEDX, rz = -24, ry = BEDTOP + .15 + RR + 5; } ink;
		double FormeX() { return BEDX + carX; }
		void Roll(double ax, double az, double bx, double bz)
		{
			const double fx0 = FormeX(), dz = bz - az, HL = RL / 2;
			const int    steps = std::max(1, (int)std::ceil(std::abs(dz) / .2));
			for (int k = 0; k < steps; ++k) {
				const double x = ax + (bx - ax) * (k + .5) / steps, z = az + dz * (k + .5) / steps, d = std::abs(dz) / steps;
				for (int r = 0; r < ROWS; ++r) {
					const double czp = -15 + (r + .5) * 30 / ROWS;
					if (std::abs(czp - z) > .6) continue;
					for (int c = 0; c < COLS; ++c) {
						if (!InCell(c, r)) continue;
						const double cxp = fx0 + 22 - (c + .5) * 44 / COLS;
						if (std::abs(cxp - x) < HL) cov[r * COLS + c] += (float)(d * .283);
					}
				}
			}
			drumA += dz / RR;
		}
		struct InkScore { double even; int heavy; double score; };
		InkScore ScoreInk()
		{
			int n = 0, g = 0, b = 0;
			for (int r = 0; r < ROWS; ++r) for (int c = 0; c < COLS; ++c) {
				if (!InCell(c, r)) continue;
				++n; const float v = cov[r * COLS + c];
				if (v > 2.6f) ++b; else if (v >= .8f) ++g;
			}
			return { (double)g / n, b, 100.0 * g / n - b * 3 };
		}
		void InkStart()
		{
			View("ink"); bedTarget = 0; sheetShown = false;
			for (int r = 0; r < ROWS; ++r) lens[r] = r == 0 ? 12 : r % 4 == 3 ? 13 + ((r * 7) % 6) : COLS;
			std::fill(std::begin(cov), std::end(cov), 0.f);
			ink = {};
			Scene::Hide(idRoller, false); Scene::Hide(idDrum, false);
			DrawForme(false);
			std::lock_guard lk(g_hudMtx); g_hud.showDone = true;
		}
		void InkDone()
		{
			if (ink.done) return;
			ink.done = true;
			{ std::lock_guard lk(g_hudMtx); g_hud.showDone = false; }
			Scene::Hide(idRoller, true); Scene::Hide(idDrum, true);
			const auto s = ScoreInk();
			Label(s.heavy ? std::to_string(s.heavy) + " over-inked" : s.even > .85 ? "Evenly inked" : "Patchy ink", s.score >= 75 ? 1 : 2);
			After(.9, [] { Label(""); });
			NextStep(s.score);
		}
		void InkFrame(bool down, bool pressed, bool released)
		{
			const auto s = ScoreInk();
			char b[96]; std::snprintf(b, sizeof b, "Even coverage %d%%%s", (int)std::round(s.even * 100), s.heavy ? (" \xC2\xB7 " + std::to_string(s.heavy) + " over-inked").c_str() : "");
			Label(b, s.heavy ? 2 : 0);
			double hx, hz;
			const bool hit = HitY(BEDTOP + .15, hx, hz);
			const double YR = BEDTOP + .15 + RR;
			if (hit) {
				hz = std::clamp(hz, -19.0, 19.0);
				if (pressed) { ink.drag = true; ink.dx = hx; ink.dz = hz; }
				if (ink.drag && down) { Roll(ink.dx, ink.dz, hx, hz); ink.dx = hx; ink.dz = hz; if (g_t - g_formeDrawn > .08) { DrawForme(false); g_formeDrawn = g_t; } }
				ink.rx = hx; ink.rz = hz; ink.ry = ink.drag ? YR : YR + 5;
			}
			if (released) { ink.drag = false; DrawForme(false); }
			Scene::Place(idRoller, L(ink.rx, ink.ry, ink.rz), {});
			Scene::Place(idDrum, L(ink.rx, ink.ry, ink.rz), RotX(drumA));
		}

		// ================================================================ 2. lay the paper (P3.paper)
		struct Paper { bool drag = false, placed = false; double hx = 0, hz = 0, x0 = 0, y0 = 0; } paper;
		void PaperStart()
		{
			View("ink"); bedTarget = 0; Label("Drag the sheet onto the inked type");
			sheetShown = true; sheetPrinted = false; sheetX = 0; sheetY = -34; sheetLift = 6; paper = {};
		}
		void PaperFrame(double dt, bool down, bool pressed, bool released)
		{
			if (!paper.drag) sheetLift = paper.placed ? std::max(0.0, sheetLift - dt * 30) : std::max(2.0, sheetLift - dt * 20);
			double hx, hz;
			if (pressed && !paper.placed && HitY(BEDTOP + 2, hx, hz)) { paper.drag = true; paper.hx = hx; paper.hz = hz; paper.x0 = sheetX; paper.y0 = sheetY; sheetLift = 2.5; }
			if (paper.drag && down && HitY(BEDTOP + 2, hx, hz)) { sheetX = paper.x0 + (hx - paper.hx); sheetY = paper.y0 - (hz - paper.hz); }
			if (released && paper.drag) {
				paper.drag = false;
				const double d = std::hypot(sheetX, sheetY);
				if (d > 3.5) { Label("Line it up over the type"); return; }
				sheetX = sheetY = 0; paper.placed = true; Label("Laid square on the type", 1);
				// frisket and tympan fold down over the sheet, then the rounce runs the carriage in under the platen
				After(.6, [d] {
					Label(""); View("pull");
					TweenTo(frisketA, DEG(-134), .7, [d] { TweenTo(tympanA, DEG(-136), .9, [d] { bedTarget = -BEDX; After(1.4, [d] { NextStep(100 - d * 4); }); }); });
				});
			}
		}

		// ================================================================ 3. pull the press (P3.pull): two pulls
		struct Pull { bool drag = false, ready = false, torn = false; float startX = 0; double want = 0; int pull = 0; double doneV = -1; std::vector<double> scores; } pl;
		void PullStart()
		{
			View("pull"); Label("First pull"); pl = {}; pullP = 0;
			After(.5, [] { pl.ready = true; });
			std::lock_guard lk(g_hudMtx); g_hud.gauge = true;
		}
		void PullRelease()
		{
			if (pl.doneV >= 0) return;
			pl.drag = false;
			const double lo = .66, hi = .80, mid = (lo + hi) / 2, hw = (hi - lo) / 2, d = std::abs(pullP - mid);
			pl.doneV = pl.torn ? 10 : d <= hw ? 100 - d / hw * 25 : std::max(0.0, 75 - (d - hw) * 420);
			pl.scores.push_back(pl.doneV);
			Label(pl.torn ? "The paper tore" : pl.doneV >= 75 ? "A clean impression" : "Uneven impression", pl.torn || pl.doneV < 50 ? 2 : 1);
			After(.9, [] {
				if (pl.pull == 0 && !pl.torn) { pl.pull = 1; pl.doneV = -1; pl.ready = false; Label("Second pull"); After(.5, [] { pl.ready = true; }); return; }
				{ std::lock_guard lk(g_hudMtx); g_hud.gauge = false; }
				double avg = 0; for (double s : pl.scores) avg += s; avg /= pl.scores.size();
				Label(""); bedTarget = 0; View("ink");
				const bool torn = pl.torn;
				After(1.1, [avg, torn] { TweenTo(tympanA, 0, .9, [avg, torn] { TweenTo(frisketA, 0, .7); sheetPrinted = !torn; After(.9, [avg] { NextStep(avg); }); }); });
			});
		}
		void PullFrame(double dt, float mx, bool down, bool pressed, bool released)
		{
			float sw, sh; Overlay::ScreenSize(sw, sh);
			if (pressed && pl.doneV < 0 && pl.ready) { pl.drag = true; pl.startX = mx; pl.want = pullP; }
			if (pl.drag && down) pl.want = std::clamp((mx - pl.startX) / (sw * .45), 0.0, 1.02);
			if (pl.drag && pl.doneV < 0) { pullP += (pl.want - pullP) * std::min(1.0, dt * 14); if (pullP >= 1) { pullP = 1; pl.torn = true; PullRelease(); } }
			else if (pullP > 0) pullP = std::max(0.0, pullP - dt * (pl.doneV < 0 ? .8 : 1.4));
			if (released && pl.drag) { if (pullP > .08) PullRelease(); pl.drag = false; }
			std::lock_guard lk(g_hudMtx); g_hud.p = (float)pullP;
		}

		// ================================================================ 4. bind the book (P3.bind)
		struct Bind
		{
			std::string phase = "punch";
			int next = 0, si = 0;
			double holes[5][2];         // x, z
			double hitT = -9, awX = 0, awZ = 0;
			std::vector<std::pair<double, double>> per; std::vector<char> cut;   // the chalk line's points, cut or not
			std::vector<std::pair<double, double>> trail;
			double devSum = 0, devN = 0; int cutScore = 0; bool drag = false;
			double shX = 0, shZ = 0, shA = 0;
			std::vector<char> glue; double brX = 0, brZ = 0;
			double bkX = 0, bkY = 0, bkZ = 0, dragDx = 0, dragDz = 0, homeX = 0, homeY = 0, homeZ = 0;
			double fold = 0, foldBase = 0, foldDragX = 0, pT = 0; bool coverShown = false, sent = false;
		} bd;
		const double HX = TX + 12, HZ = TZ - 14;   // the hide and the cover rig
		double TOP() { return Y0 + 3.42; }
		void ShowMark()
		{
			for (int k = 0; k < 5; ++k) Scene::Hide(idMark[k], true);
			const int k = bd.phase == "punch" ? bd.next : bd.phase == "sew" ? bd.si : -1;
			if (k >= 0 && k < 5) Scene::Hide(idMark[k], false);
		}
		void PlaceBlock()   // the block and everything on it ride together (the preview attaches the string to it)
		{
			const V at = L(bd.bkX, bd.bkY, bd.bkZ);
			for (Scene::Id id : { idBlock }) Scene::Place(id, at, {});
			for (int k = 0; k < 5; ++k) { Scene::Place(idMark[k], at, {}); Scene::Place(idHole[k], at, {}); }
			for (int k = 2; k <= 5; ++k) Scene::Place(idSew[k], at, {});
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
			Label("Punch the holes along the spine: click each gold mark");
			ShowMark();
			// the chalk outline's points (opened cover plus turn-in): every half unit round the rectangle
			for (double x = -OX; x <= OX; x += .5) { bd.per.push_back({ x, -OZ }); bd.per.push_back({ x, OZ }); }
			for (double z = -OZ + .5; z < OZ; z += .5) { bd.per.push_back({ -OX, z }); bd.per.push_back({ OX, z }); }
			bd.cut.assign(bd.per.size(), 0);
			bd.glue.assign(24 * 12, 0);
		}
		void StartCut()
		{
			bd.phase = "cut"; View("cut");
			Scene::Hide(idBlock, true); for (int k = 0; k < 5; ++k) { Scene::Hide(idHole[k], true); Scene::Hide(idMark[k], true); }
			for (int k = 2; k <= 5; ++k) Scene::Hide(idSew[k], true);
			Scene::Hide(idNeedle, true); Scene::Hide(idAwl, true);
			Scene::Hide(idHide, false); Scene::Place(idHide, L(HX, Y0 + .12, HZ), {});
			Scene::Hide(idShears, false); bd.shX = HX - OX - 5; bd.shZ = HZ - OZ;
			Label("Cut the cover from this run's Leather: shears along the chalk line");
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
			if (d > 5) { bd.shX = x; bd.shZ = z; bd.trail.push_back({ 1e9, 1e9 }); Label("Bring the shears to the chalk line"); return; }
			const double cx = HX + qx + (lx - qx) * .33, cz = HZ + qz + (lz - qz) * .33;
			double fx = cx, fz = cz;
			if (!bd.trail.empty() && bd.trail.back().first < 1e8 && std::hypot(cx - bd.trail.back().first, cz - bd.trail.back().second) <= 4) { fx = bd.trail.back().first; fz = bd.trail.back().second; }
			const double Ln = std::hypot(cx - fx, cz - fz);
			const int    n = std::max(1, (int)std::ceil(Ln / .25));
			for (int k = 1; k <= n; ++k) {
				const double px = fx + (cx - fx) * k / n, pz = fz + (cz - fz) * k / n;
				for (std::size_t i = 0; i < bd.per.size(); ++i) if (std::hypot(bd.per[i].first + HX - px, bd.per[i].second + HZ - pz) < .9) bd.cut[i] = 1;
			}
			if (Ln > .05) { bd.devSum += d * n; bd.devN += n; }
			if (Ln > .4) { const double want = std::atan2(cx - fx, cz - fz); double dA = want - bd.shA; dA = std::atan2(std::sin(dA), std::cos(dA)); if (std::abs(dA) > 2.6) dA = 0; bd.shA += dA * .35; }
			bd.trail.push_back({ cx, cz });
			bd.shX = cx; bd.shZ = cz;
		}
		double CutCoverage() { double s = 0; for (char c : bd.cut) s += c; return s / bd.per.size(); }
		void FinishCut()
		{
			bd.cutScore = std::clamp((int)std::round(100 - std::max(0.0, bd.devSum / std::max(1.0, bd.devN) - .5) * 22), 0, 100);
			Scene::Hide(idShears, true);
			Label(bd.cutScore >= 80 ? "A clean cut" : bd.cutScore >= 50 ? "A little wavy" : "Ragged edges", bd.cutScore >= 50 ? 1 : 2);
			After(.9, [] {
				Scene::Hide(idHide, true); bd.phase = "glue"; View("cover");
				for (Scene::Id id : { idBack, idSpine, idFront }) Scene::Hide(id, false);
				Scene::Hide(idBrush, false); bd.brX = HX + OX + 4; bd.brZ = HZ;
				Label("Brush paste over the leather");
			});
		}
		double Paste(double x, double z)
		{
			const double lx = x - HX, lz = z - HZ; int n = 0;
			for (int r = 0; r < 12; ++r) for (int c = 0; c < 24; ++c) {
				const double cx = -OX + (c + .5) * 2 * OX / 24, cz = -OZ + (r + .5) * 2 * OZ / 12;
				char& g = bd.glue[r * 24 + c];
				if (!g && std::hypot(cx - lx, cz - lz) < 3.4) g = 1;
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
			Label("Drag the sewn book onto the pasted leather");
		}
		void BindFrame(double dt, bool down, bool pressed, bool released)
		{
			const auto& ph = bd.phase;
			double hx, hz;
			if (ph == "punch" || ph == "sew") {
				// the awl strikes and rises (k < .35), else drifts over the hole to punch next
				const int tk = std::min(bd.next, 4);
				const double k = g_t - bd.hitT;
				double& ax = bd.awX; double& az = bd.awZ;
				if (ph == "punch") {
					double ay = TOP() + 4;
					if (k < .35) ay = TOP() + 4 - std::sin(k / .35 * PI) * 3.6;
					else { ax += (bd.holes[tk][0] - ax) * std::min(1.0, dt * 8); az += (bd.holes[tk][1] - az) * std::min(1.0, dt * 8); }
					Scene::Place(idAwl, L(ax, ay, az), {});
				}
				if (pressed && HitY(TOP(), hx, hz)) {
					const int t = ph == "punch" ? bd.next : bd.si;
					if (std::hypot(hx - bd.holes[t][0], hz - bd.holes[t][1]) > 3) { Label(ph == "punch" ? "Punch at the gold mark" : "Pass the needle through the gold-marked hole"); return; }
					if (ph == "punch") {
						ax = bd.holes[t][0]; az = bd.holes[t][1]; bd.hitT = g_t;
						Scene::Hide(idHole[t], false);
						if (++bd.next < 5) Label("Punched " + std::to_string(bd.next) + " of 5");
						else { Scene::Hide(idAwl, true); bd.phase = "sew"; Scene::Hide(idNeedle, false); Label("Sew the string through each hole in turn", 1); }
						ShowMark();
						return;
					}
					Scene::Place(idNeedle, L(bd.holes[t][0], TOP() + 2 + 6, bd.holes[t][1]), {});
					if (bd.si >= 1) Scene::Hide(idSew[bd.si + 1], false);   // the run from the last hole and the wrap round the spine
					++bd.si;
					if (bd.si < 5) { Label("Stitch " + std::to_string(bd.si) + " of 5"); ShowMark(); }
					else { ShowMark(); Scene::Hide(idNeedle, true); bd.phase = "tied"; Label("Tied off", 1); After(1.8, StartCut); }
				}
				return;
			}
			if (!HitY(Y0 + .2, hx, hz)) return;
			if (ph == "cut") {
				if (pressed) { bd.drag = true; bd.trail.push_back({ 1e9, 1e9 }); CutTo(hx, hz); }
				else if (bd.drag && down) {
					CutTo(hx, hz);
					const double c = CutCoverage();
					Label("Cut " + std::to_string((int)std::round(std::min(1.0, c / .97) * 100)) + "%");
					if (c >= .97) { bd.drag = false; bd.phase = "cutdone"; FinishCut(); }
				} else if (!bd.drag) { bd.shX = hx; bd.shZ = hz; }
				if (released) bd.drag = false;
				const double lift = bd.drag ? .12 : 3;
				Scene::Place(idShears, L(bd.shX, Y0 + lift, bd.shZ), RotY3(bd.shA) * RotX(.28) * RotZ3(.95) * RotY3(-PI / 2), .32f);
			} else if (ph == "glue") {
				if (pressed) bd.drag = true;
				if (released) bd.drag = false;
				bd.brX = hx; bd.brZ = hz;
				Scene::Place(idBrush, L(hx, bd.drag ? Y0 + .25 : Y0 + 4, hz), {});
				if (bd.drag && down) {
					const double c = Paste(hx, hz);
					Label("Pasted " + std::to_string((int)std::round(std::min(1.0, c / .92) * 100)) + "%");
					if (c >= .92) {
						bd.drag = false; bd.phase = "pasted"; Label("Pasted", 1);
						for (Scene::Id id : { idBack, idSpine, idFront }) Scene::Hide(id, true);
						for (Scene::Id id : { idBackP, idSpineP, idFrontP }) Scene::Hide(id, false);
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
						for (Scene::Id id : { idBackP, idSpineP, idFrontP }) Scene::Hide(id, true);   // the outside shows clean leather
						for (Scene::Id id : { idBack, idSpine, idFront }) Scene::Hide(id, false);
						Label("Fold the leather over: drag the free side across the book", 1);
					} else { bd.bkY = Y0 + 1.7 + .2; Label("Set it on the leather, spine to the fold line"); }
				}
				PlaceBlock();
			} else if (ph == "fold") {
				if (pressed && hx > HX + SP - 2) { bd.drag = true; bd.foldDragX = hx; }
				if (bd.drag && down) {
					bd.fold = std::clamp(bd.foldBase + (bd.foldDragX - hx) / 24, 0.0, 1.0);
					if (bd.fold >= .97) { bd.fold = 1; bd.drag = false; bd.phase = "done"; bd.pT = g_t; Label("Folded over", 1); }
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
					Label("Bound", 1);
				}
				if (k > 2.4 && !bd.sent) { bd.sent = true; Label(""); NextStep(bd.cutScore); }
			}
			PlaceRig();
		}

		// ================================================================ the run (startStep / finish)
		const char* STEPS[4][2] = {
			{ "Ink the type", "Roll the ink roller up and down the type: hold the button and drag. Even it out, don't flood it. Done when it's even." },
			{ "Lay the paper", "Drag the sheet onto the inked type and let go; lined up, it lies square." },
			{ "Pull the press", "Two pulls. Hold and drag right to haul the bar round; let go in the gold band. Pull to the end and the paper tears." },
			{ "Bind the book", "Punch five holes along the spine and sew them; cut the cover from the hide along the chalk line; paste it, set the book on it and fold the leather over." } };

		void StartStep(int i)
		{
			g_step = i;
			{ std::lock_guard lk(g_hudMtx); g_hud.step = i; g_hud.title = std::to_string(i + 1) + " of 4 \xC2\xB7 " + STEPS[i][0]; g_hud.hint = STEPS[i][1]; }
			if (i == 0) InkStart(); else if (i == 1) PaperStart(); else if (i == 2) PullStart(); else BindStart();
		}

		void Finish();
		void NextStep(double score)
		{
			g_scores.push_back(score);
			if (g_scores.size() >= 4) Finish(); else After(.4, [n = (int)g_scores.size()] { StartStep(n); });
		}

		void Close()
		{
			g_running = false;
			Scene::Close();
			for (auto& [n, t] : g_oldTex) if (t) t->Release();
			g_oldTex.clear();
			if (g_formeTex) { g_formeTex->Release(); g_formeTex = nullptr; }
		}

		// finish(): the copies go to the printed stock, the materials are used up; the menu comes back with the result
		void Finish()
		{
			double avg = 0; for (double s : g_scores) avg += s; avg /= 4;
			const auto grade = rules::GradeOf(avg);
			auto& st = GetState();
			auto  j = nlohmann::json::parse(st.page.empty() ? "{}" : st.page, nullptr, false);
			std::string result;
			if (j.is_object() && j["lib"].is_array() && g_book < (int)j["lib"].size()) {
				const auto& b = j["lib"][g_book];
				const std::string gname = rules::GradeName(grade);
				const auto nd = rules::NeedsFor(g_pages, g_copies);   // the materials for this run (the menu measured the pages)
				const int take[5] = { nd.paper, nd.ink, nd.charcoal, nd.strips, nd.leather };
				for (int i = 0; i < 5; ++i) j["inv"][rules::kItems[i].key] = j["inv"].value(rules::kItems[i].key, 0) - take[i];
				bool merged = false;
				for (auto& s : j["stock"]) if (s.value("book", -1) == g_book && s.value("grade", "") == gname) { s["n"] = s.value("n", 0) + g_copies; merged = true; }
				if (!merged) j["stock"].push_back({ { "book", g_book }, { "grade", gname }, { "n", g_copies } });
				const long long value = rules::BookValue(rules::VisibleLength(b.value("text", "")), rules::LevelOf(j.value("xp", 0)), grade);
				char hint[256];
				std::snprintf(hint, sizeof hint, "Ink %d \xC2\xB7 Paper %d \xC2\xB7 Press %d \xC2\xB7 Binding %d \xE2\x86\x92 average %d. Fine is 80+, Smudged is under 50. Each copy is worth %lldg.",
					(int)std::round(g_scores[0]), (int)std::round(g_scores[1]), (int)std::round(g_scores[2]), (int)std::round(g_scores[3]), (int)std::round(avg), value);
				result = gname + ": " + std::to_string(g_copies) + (g_copies > 1 ? " copies" : " copy") + " of \"" + b.value("title", "") + "\"\n" + hint;
				sync::FromPage(j.dump());
			}
			Close();
			hq::menu::ShowResult(result);
			hq::overlay::Open("print");
		}

		void Abort()   // Esc, or the scene's menu went away: nothing used, nothing printed
		{
			if (!g_running) return;
			Close();
			hq::overlay::Open("print");
		}
	}

	// ---------------------------------------------------------------- outside
	void Start(int book, int copies, int pages)
	{
		if (g_running) return;
		auto& st = GetState();
		if (book < 0 || book >= (int)st.lib.size()) return;
		g_book = book; g_copies = std::max(1, copies); g_pages = std::max(1, pages);
		g_scores.clear(); g_timers.clear(); g_tweens.clear(); g_t = 0;
		bedTarget = carX = tympanA = frisketA = pullP = drumA = 0; sheetShown = sheetPrinted = false;
		Scene::Open();
		auto add = [](const char* m) { return Scene::Add(std::string("Hearthquill\\Lab\\") + m + ".nif"); };
		idFloor = add("Floor"); idFrame = add("PressFrame"); idScrew = add("PressScrew"); idLever = add("PressLever"); idPlaten = add("PressPlaten");
		idCarriage = add("PressCarriage"); idTympan = add("PressTympan"); idFrisket = add("PressFrisket"); idForme = add("Forme");
		idSheet = add("Sheet"); idSheetP = add("SheetPrinted"); idRoller = add("Roller"); idDrum = add("RollerDrum");
		idAwl = add("Awl"); idNeedle = add("Needle"); idBrush = add("Brush"); idBlock = add("Block"); idHide = add("Hide");
		idBack = add("CoverBack"); idSpine = add("CoverSpine"); idFront = add("CoverFront");
		idBackP = add("CoverBackPasted"); idSpineP = add("CoverSpinePasted"); idFrontP = add("CoverFrontPasted");
		for (int k = 0; k < 5; ++k) { idMark[k] = add(("Mark" + std::to_string(k + 1)).c_str()); idHole[k] = add(("Hole" + std::to_string(k + 1)).c_str()); }
		for (int k = 2; k <= 5; ++k) idSew[k] = add(("Sew" + std::to_string(k)).c_str());
		idShears = Scene::Add("Clutter\\Ruins\\RuinsScissor01.nif");   // the vanilla embalming scissors
		const auto& b = st.lib[book];
		idBook = Scene::Add(pool::CoverModel(b.cover, b.dye));
		for (Scene::Id id : { idSheet, idSheetP, idRoller, idDrum, idAwl, idNeedle, idBrush, idBlock, idHide, idBack, idSpine, idFront, idBackP, idSpineP, idFrontP, idShears, idBook }) Scene::Hide(id, true);
		for (int k = 0; k < 5; ++k) { Scene::Hide(idMark[k], true); Scene::Hide(idHole[k], true); }
		for (int k = 2; k <= 5; ++k) Scene::Hide(idSew[k], true);
		Scene::Place(idFloor, { 0, 0, 0 }, {});
		// the preview's room: dark, a warm candle
		Render3D::Frame place;
		place.own = true;
		place.backdrop[0] = .09f; place.backdrop[1] = .067f; place.backdrop[2] = .047f;
		place.keyColor[0] = 1.f; place.keyColor[1] = .85f; place.keyColor[2] = .7f;
		place.sky[0] = .12f; place.sky[1] = .1f; place.sky[2] = .09f; place.ground[0] = .05f; place.ground[1] = .04f; place.ground[2] = .03f;
		const V candle = L(-110, 200, -140);
		place.lamp[0] = (float)candle.x; place.lamp[1] = (float)candle.y; place.lamp[2] = (float)candle.z; place.lamp[3] = 700;
		place.lampColor[0] = 1.6f; place.lampColor[1] = 1.1f; place.lampColor[2] = .6f;
		Scene::SetPlace(place);
		Scene::SetShadowBox({ 20, 0, 60 }, 260, 160);
		View("idle");
		g_running = true;
		DrawForme(true);
		StartStep(0);
	}

	bool Running() { return g_running; }

	void Input(float x, float y, bool down) { std::lock_guard lk(g_inMtx); g_in = { x, y, down }; }

	void DrawHud()
	{
		Hud h; { std::lock_guard lk(g_hudMtx); h = g_hud; }
		const auto& io = ImGui::GetIO();
		ImGui::SetNextWindowPos({ 30, 30 });
		ImGui::SetNextWindowSize({ 520, 0 });
		ImGui::Begin("##run", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_AlwaysAutoResize);
		ImGui::PushFont(hq::overlay::GetFonts().head); ImGui::TextColored({ .847f, .706f, .416f, 1 }, "%s", h.title.c_str()); ImGui::PopFont();
		ImGui::TextWrapped("%s", h.hint.c_str());
		if (h.showDone && ImGui::Button("DONE", { 120, 40 })) g_doneClicked = true;
		ImGui::TextDisabled("Esc stops the run: nothing is used up.");
		ImGui::End();
		if (!h.label.empty()) {   // #p3label: the step's running word, low in the middle
			const ImVec2 ts = ImGui::CalcTextSize(h.label.c_str());
			const ImVec2 p{ io.DisplaySize.x / 2 - ts.x / 2, io.DisplaySize.y * .82f };
			auto* dl = ImGui::GetForegroundDrawList();
			dl->AddRectFilled(p - ImVec2(16, 8), p + ts + ImVec2(16, 8), IM_COL32(12, 9, 6, 200));
			const ImU32 c = h.labelKind == 1 ? IM_COL32(0xe7, 0xc7, 0x7c, 255) : h.labelKind == 2 ? IM_COL32(0xc9, 0x90, 0x7a, 255) : IM_COL32(0xec, 0xe2, 0xce, 255);
			dl->AddText(p, c, h.label.c_str());
		}
		if (h.gauge) {   // the pull gauge: the arc, the gold band (.66-.80), the red end, the needle
			auto* dl = ImGui::GetForegroundDrawList();
			const ImVec2 c{ io.DisplaySize.x - 200, io.DisplaySize.y - 120 };
			const float  r = 80;
			auto arc = [&](float a, float b, ImU32 col) { dl->PathArcTo(c, r, (float)PI + a * (float)PI, (float)PI + b * (float)PI, 32); dl->PathStroke(col, 0, 14); };
			arc(0, 1, IM_COL32(0, 0, 0, 140)); arc(.66f, .80f, IM_COL32(0xd8, 0xb4, 0x6a, 255)); arc(.95f, 1, IM_COL32(0xa0, 0x45, 0x3a, 255));
			const float a = (float)PI + h.p * (float)PI;
			dl->AddLine(c, c + ImVec2(std::cos(a) * 74, std::sin(a) * 74), IM_COL32(0xec, 0xe2, 0xce, 255), 4);
			dl->AddCircleFilled(c, 7, IM_COL32(0x5a, 0x3d, 0x22, 255));
		}
		if (ImGui::IsKeyPressed(ImGuiKey_Enter) && h.showDone) g_doneClicked = true;
		if (ImGui::IsKeyPressed(ImGuiKey_Escape)) SKSE::GetTaskInterface()->AddTask([] { Abort(); });   // (main thread)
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
		static bool s_was = false;
		In in; { std::lock_guard lk(g_inMtx); in = g_in; }
		const bool pressed = in.down && !s_was, released = !in.down && s_was;
		s_was = in.down;
		if (g_step == 0) { if (g_doneClicked.exchange(false)) InkDone(); else if (!ink.done) InkFrame(in.down, pressed, released); }
		else if (g_step == 1) PaperFrame(dt, in.down, pressed, released);
		else if (g_step == 2) PullFrame(dt, in.x, in.down, pressed, released);
		else BindFrame(dt, in.down, pressed, released);
		for (auto it = g_oldTex.begin(); it != g_oldTex.end();) { if (--it->first <= 0) { it->second->Release(); it = g_oldTex.erase(it); } else ++it; }
		PlacePress(dt);
	}

	void Abort() { hq::print::Abort(); }
}
