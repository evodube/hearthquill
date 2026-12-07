#include "PCH.h"
#include <imgui.h>
#include "Overlay.h"
#include "Menu.h"
#include "Book.h"
#include <cstdio>
#include <fstream>
#include <sstream>
struct Img { int w, h; std::vector<unsigned char> px; };
std::string g_dataDir = DATA_DIR;   // (build.sh passes the repo's data folder)
std::string g_sample;
namespace hq::overlay { extern Fonts g_f; extern RunFonts g_r; }
static ImVec4 Hex(std::uint32_t rgb, float a = 1) { return { ((rgb >> 16) & 255) / 255.f, ((rgb >> 8) & 255) / 255.f, (rgb & 255) / 255.f, a }; }
static void Theme() {
	auto& s = ImGui::GetStyle();
	s.WindowRounding = s.FrameRounding = s.ChildRounding = s.PopupRounding = s.ScrollbarRounding = s.GrabRounding = 0;
	s.WindowBorderSize = s.FrameBorderSize = 1; s.WindowPadding = { 22, 18 }; s.FramePadding = { 12, 7 }; s.ItemSpacing = { 10, 9 };
	auto* c = s.Colors;
	c[ImGuiCol_WindowBg] = Hex(0x17110c); c[ImGuiCol_ChildBg] = Hex(0x0c0906, .72f); c[ImGuiCol_PopupBg] = Hex(0x1d150e);
	c[ImGuiCol_Border] = Hex(0xece2ce, .28f); c[ImGuiCol_Text] = Hex(0xece2ce); c[ImGuiCol_TextDisabled] = Hex(0xa89a82);
	c[ImGuiCol_FrameBg] = Hex(0x0c0906, .8f); c[ImGuiCol_FrameBgHovered] = Hex(0x2a1f14); c[ImGuiCol_FrameBgActive] = Hex(0x3a2a1a);
	c[ImGuiCol_Button] = Hex(0xd8b46a, .10f); c[ImGuiCol_ButtonHovered] = Hex(0xd8b46a, .22f); c[ImGuiCol_ButtonActive] = Hex(0xd8b46a, .35f);
	c[ImGuiCol_Header] = Hex(0xd8b46a, .18f); c[ImGuiCol_HeaderHovered] = Hex(0xd8b46a, .26f); c[ImGuiCol_HeaderActive] = Hex(0xd8b46a, .34f);
	c[ImGuiCol_CheckMark] = c[ImGuiCol_SliderGrab] = Hex(0xd8b46a); c[ImGuiCol_Separator] = Hex(0xece2ce, .28f);
	c[ImGuiCol_ScrollbarBg] = Hex(0, 0); c[ImGuiCol_ScrollbarGrab] = Hex(0xd8b46a, .3f); c[ImGuiCol_TextSelectedBg] = Hex(0xd8b46a, .35f);
	c[ImGuiCol_TableHeaderBg] = Hex(0xd8b46a, .10f); c[ImGuiCol_TableRowBgAlt] = Hex(0xece2ce, .03f); c[ImGuiCol_TableBorderLight] = Hex(0xece2ce, .12f); c[ImGuiCol_TableBorderStrong] = Hex(0xece2ce, .28f);
}
static ImFont* Load(const char* f, float px) {
	static const ImWchar ranges[] = { 0x0020, 0x00FF, 0x2010, 0x2027, 0x2212, 0x2212, 0 };
	return ImGui::GetIO().Fonts->AddFontFromFileTTF((g_dataDir + "/Fonts/" + f).c_str(), px, nullptr, ranges);
}
// ---- a software rasterizer for ImDrawData (textured, vertex-coloured triangles, alpha over, clip rects)
static int W = 1920, H = 1080;
static std::vector<float> fb;
static unsigned char* g_font; static int g_fw, g_fh;
static void Sample(void* tex, float u, float v, float out[4]) {
	if (!tex) { out[0] = out[1] = out[2] = out[3] = 1; return; }
	const unsigned char* px; int tw, th;
	if (tex == (void*)1) { px = g_font; tw = g_fw; th = g_fh; } else { auto* im = (Img*)tex; px = im->px.data(); tw = im->w; th = im->h; }
	float x = u * tw - .5f, y = v * th - .5f; int x0 = (int)std::floor(x), y0 = (int)std::floor(y); float fx = x - x0, fy = y - y0;
	auto at = [&](int xx, int yy, int c) { xx = std::clamp(xx, 0, tw - 1); yy = std::clamp(yy, 0, th - 1); return px[(yy * tw + xx) * 4 + c] / 255.f; };
	for (int c = 0; c < 4; ++c) out[c] = at(x0, y0, c) * (1 - fx) * (1 - fy) + at(x0 + 1, y0, c) * fx * (1 - fy) + at(x0, y0 + 1, c) * (1 - fx) * fy + at(x0 + 1, y0 + 1, c) * fx * fy;
}
static void Raster(ImDrawData* dd) {
	for (int n = 0; n < dd->CmdListsCount; ++n) {
		const ImDrawList* cl = dd->CmdLists[n];
		for (auto& cmd : cl->CmdBuffer) {
			if (cmd.UserCallback) continue;
			const int cx0 = std::max(0, (int)cmd.ClipRect.x), cy0 = std::max(0, (int)cmd.ClipRect.y), cx1 = std::min(W, (int)cmd.ClipRect.z), cy1 = std::min(H, (int)cmd.ClipRect.w);
			for (unsigned i = 0; i < cmd.ElemCount; i += 3) {
				const ImDrawVert* v[3]; for (int k = 0; k < 3; ++k) v[k] = &cl->VtxBuffer[cmd.VtxOffset + cl->IdxBuffer[cmd.IdxOffset + i + k]];
				float minx = std::min({ v[0]->pos.x, v[1]->pos.x, v[2]->pos.x }), maxx = std::max({ v[0]->pos.x, v[1]->pos.x, v[2]->pos.x });
				float miny = std::min({ v[0]->pos.y, v[1]->pos.y, v[2]->pos.y }), maxy = std::max({ v[0]->pos.y, v[1]->pos.y, v[2]->pos.y });
				int x0 = std::max(cx0, (int)std::floor(minx)), x1 = std::min(cx1 - 1, (int)std::ceil(maxx)), y0 = std::max(cy0, (int)std::floor(miny)), y1 = std::min(cy1 - 1, (int)std::ceil(maxy));
				float ax = v[0]->pos.x, ay = v[0]->pos.y, bx = v[1]->pos.x, by = v[1]->pos.y, ccx = v[2]->pos.x, ccy = v[2]->pos.y;
				float area = (bx - ax) * (ccy - ay) - (by - ay) * (ccx - ax);
				if (std::abs(area) < 1e-6f) continue;
				for (int y = y0; y <= y1; ++y) for (int x = x0; x <= x1; ++x) {
					float px = x + .5f, py = y + .5f;
					float w0 = ((bx - px) * (ccy - py) - (by - py) * (ccx - px)) / area, w1 = ((ccx - px) * (ay - py) - (ccy - py) * (ax - px)) / area, w2 = 1 - w0 - w1;
					if (w0 < -1e-4f || w1 < -1e-4f || w2 < -1e-4f) continue;
					float u = w0 * v[0]->uv.x + w1 * v[1]->uv.x + w2 * v[2]->uv.x, vv = w0 * v[0]->uv.y + w1 * v[1]->uv.y + w2 * v[2]->uv.y;
					float col[4]; for (int c = 0; c < 4; ++c) col[c] = (w0 * ((v[0]->col >> (8 * c)) & 255) + w1 * ((v[1]->col >> (8 * c)) & 255) + w2 * ((v[2]->col >> (8 * c)) & 255)) / 255.f;
					float t[4]; Sample((void*)cmd.TextureId, u, vv, t);
					float a = col[3] * t[3]; float* d = &fb[(y * W + x) * 3];
					for (int c = 0; c < 3; ++c) d[c] = d[c] * (1 - a) + col[c] * t[c] * a;
				}
			}
		}
	}
}
int main(int argc, char** argv) {
	{ std::ifstream f(argv[1]); std::stringstream ss; ss << f.rdbuf(); g_sample = ss.str(); }
	const std::string outDir = argv[2];
	ImGui::CreateContext();
	auto& io = ImGui::GetIO(); io.DisplaySize = { (float)W, (float)H }; io.IniFilename = nullptr;
	using namespace hq::overlay;
	g_f.ui = Load("BarlowCondensed-Medium.ttf", 19); g_f.uiBig = Load("BarlowCondensed-SemiBold.ttf", 24);
	g_f.head = Load("Cinzel-SemiBold.ttf", 22); g_f.headBig = Load("Cinzel-SemiBold.ttf", 34);
	g_f.book = Load("IMFellEnglish-Regular.ttf", 30); g_f.bookItalic = Load("IMFellEnglish-Italic.ttf", 30);
	hq::book::SetEm(hq::book::EmFactorOf((g_dataDir + "/Fonts/IMFellEnglish-Regular.ttf").c_str()));
	io.FontDefault = g_f.ui;
	io.Fonts->GetTexDataAsRGBA32(&g_font, &g_fw, &g_fh); io.Fonts->SetTexID((ImTextureID)1);
	Theme();
	for (int a = 3; a < argc; ++a) {
		std::string tab = argv[a];
		hq::menu::OnOpen(tab);
		for (int f = 0; f < 4; ++f) {
			io.DeltaTime = 1 / 60.f;
			io.AddMousePosEvent(-100, -100);
			ImGui::NewFrame();
			// the game's view behind the menu
			hq::menu::Draw();
			ImGui::Render();
		}
		fb.assign(W * H * 3, 0); for (int i = 0; i < W * H; ++i) { fb[i * 3] = .23f; fb[i * 3 + 1] = .25f; fb[i * 3 + 2] = .27f; }
		Raster(ImGui::GetDrawData());
		std::vector<unsigned char> out(W * H * 3); for (size_t i = 0; i < out.size(); ++i) out[i] = (unsigned char)std::clamp(fb[i] * 255.f + .5f, 0.f, 255.f);
		FILE* fp = fopen((outDir + "/" + tab + ".ppm").c_str(), "wb"); fprintf(fp, "P6 %d %d 255\n", W, H); fwrite(out.data(), 1, out.size(), fp); fclose(fp);
	}
}
