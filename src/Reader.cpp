#include "Reader.h"
#include "Audio.h"

#define IMGUI_DEFINE_MATH_OPERATORS
#include <imgui.h>

namespace hq::reader
{
	using namespace book;

	namespace
	{
		ImU32 Col(std::uint32_t rgb, float a = 1) { return IM_COL32((rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255, static_cast<int>(a * 255)); }

		// one page at `o` (top-left) and scale `s`; side 'l' / 'r' for the spine shadow
		void DrawPage(ImDrawList* dl, const View& v, int k, ImVec2 o, float s, char side, const Fonts& f)
		{
			const ImVec2 e = o + ImVec2(kPageW, kPageH) * s;
			if (k < 0 || k >= static_cast<int>(v.pages.size())) {   // .page.blank
				dl->AddRectFilledMultiColor(o, e, Col(0xe6d5ad), Col(0xe6d5ad), Col(0xdcc799), Col(0xdcc799));
				return;
			}
			dl->AddRectFilledMultiColor(o, e, Col(0xecdcb6), Col(0xecdcb6), Col(0xe2cfa3), Col(0xe2cfa3));   // linear-gradient(#ecdcb6,#e2cfa3)
			// the vignette and the inset shadow toward the spine
			const float sh = 22 * s;
			if (side == 'l') dl->AddRectFilledMultiColor({ e.x - sh, o.y }, e, Col(0x46280f, 0), Col(0x46280f, .45f), Col(0x46280f, .45f), Col(0x46280f, 0));
			else dl->AddRectFilledMultiColor(o, { o.x + sh, e.y }, Col(0x46280f, .45f), Col(0x46280f, 0), Col(0x46280f, 0), Col(0x46280f, .45f));
			std::vector<Placed> placed;
			const auto [a, b] = v.pages[k];
			Layout(v.tok, a, b, f, &placed);
			const ImVec2 box = o + ImVec2(kPadX, kPadT) * s;
			dl->PushClipRect(o, e, true);
			for (const auto& p : placed) {
				const Tok& x = v.tok[p.tok];
				ImFont*    font = x.i && f.italic ? f.italic : f.regular;
				if (!font) continue;
				const float  sz = p.px * Em() * s;                       // ImGui size for this CSS px
				const ImVec2 at = box + ImVec2(p.x, p.y + (p.lineH - p.px * Em()) / 2) * s;
				dl->AddText(font, sz, at, Col(0x3a2716), x.s.c_str());
				if (x.b) dl->AddText(font, sz, at + ImVec2(.6f * s, 0), Col(0x3a2716), x.s.c_str());   // synthesised bold
				if (x.u) {
					const float w = font->CalcTextSizeA(sz, FLT_MAX, 0, x.s.c_str()).x;
					dl->AddLine(at + ImVec2(0, sz * .95f), at + ImVec2(w, sz * .95f), Col(0x3a2716), std::max(1.f, s));
				}
			}
			if (k > 0 && f.regular) {   // .pn: the page number, centred 16px from the bottom
				const std::string n = std::to_string(k + 1);
				const float       sz = 13 * Em() * s;
				const float       w = f.regular->CalcTextSizeA(sz, FLT_MAX, 0, n.c_str()).x;
				dl->AddText(f.regular, sz, { (o.x + e.x - w) / 2, e.y - 16 * s - sz }, Col(0x7a5a38), n.c_str());
			}
			dl->PopClipRect();
		}

		// squeeze what was drawn since vertex `from` toward x = spine, by `scale` (the fold), and shade it
		void Fold(ImDrawList* dl, int from, float spine, float scale)
		{
			for (int i = from; i < dl->VtxBuffer.Size; ++i) dl->VtxBuffer[i].pos.x = spine + (dl->VtxBuffer[i].pos.x - spine) * scale;
		}
	}

	void Set(View& v, const std::string& title, const std::string& author, const std::string& text, const Fonts& f)
	{
		const std::size_t key = std::hash<std::string>{}(title + '\x1f' + author + '\x1f' + text);
		if (key == v.key && !v.pages.empty()) return;
		v.key = key;
		v.tok = Tokenize(text, &title, &author);
		v.pages = Paginate(v.tok, f);
		if (v.i >= static_cast<int>(v.pages.size())) v.i = std::max(0, static_cast<int>(v.pages.size()) - 1) & ~1;
		v.to = -1;
	}

	void Draw(View& v, float width, const Fonts& f, bool keys)
	{
		const int   n = static_cast<int>(v.pages.size());
		const float sc = std::min(1.25f, (width - 8) / (kPageW * 2));
		const ImVec2 o = ImGui::GetCursorScreenPos() + ImVec2(std::max(0.f, (width - kPageW * 2 * sc) / 2), 0);
		const float pw = kPageW * sc, spine = o.x + pw;
		auto*       dl = ImGui::GetWindowDrawList();
		// the spread's drop shadow (box-shadow 0 18px 40px)
		for (int k = 0; k < 6; ++k) dl->AddRectFilled(o + ImVec2(-k * 3.f, 10.f + k * 3), o + ImVec2(pw * 2 + k * 3, kPageH * sc + 10 + k * 3), Col(0, .08f));
		if (v.to >= 0) {
			v.t += ImGui::GetIO().DeltaTime / .7f;   // the preview's turn takes about .7s
			const bool fwd = v.to > v.i;
			const int  oldL = v.i, oldR = v.i + 1, newL = v.to, newR = v.to + 1;
			// under the leaf: the page that stays until it's covered, and the page that's revealed
			DrawPage(dl, v, fwd ? oldL : newL, o, sc, 'l', f);
			DrawPage(dl, v, fwd ? newR : oldR, { spine, o.y }, sc, 'r', f);
			const float u = std::min(1.f, v.t);
			if (u < .5f) {   // the old page folds up to the spine
				const float k = std::cos(u * 3.14159265f);   // 1 -> 0
				const int   from = dl->VtxBuffer.Size;
				DrawPage(dl, v, fwd ? oldR : oldL, fwd ? ImVec2(spine, o.y) : o, sc, fwd ? 'r' : 'l', f);
				Fold(dl, from, spine, k);
				const float x0 = spine + (fwd ? 0 : -pw * k), x1 = spine + (fwd ? pw * k : 0);
				dl->AddRectFilled({ x0, o.y }, { x1, o.y + kPageH * sc }, Col(0x1e1006, .45f * (1 - k)));
			} else {         // then the new page unfolds from it
				const float k = -std::cos(u * 3.14159265f);  // 0 -> 1
				const int   from = dl->VtxBuffer.Size;
				DrawPage(dl, v, fwd ? newL : newR, fwd ? o : ImVec2(spine, o.y), sc, fwd ? 'l' : 'r', f);
				Fold(dl, from, spine, k);
				const float x0 = spine + (fwd ? -pw * k : 0), x1 = spine + (fwd ? 0 : pw * k);
				dl->AddRectFilled({ x0, o.y }, { x1, o.y + kPageH * sc }, Col(0x1e1006, .45f * (1 - k)));
			}
			if (v.t >= 1) { v.i = v.to; v.to = -1; v.t = 0; }
		} else {
			DrawPage(dl, v, v.i, o, sc, 'l', f);
			DrawPage(dl, v, v.i + 1, { spine, o.y }, sc, 'r', f);
		}
		// click a half to turn that way (spread.onclick)
		ImGui::SetCursorScreenPos(o);
		ImGui::InvisibleButton("spread", { pw * 2, kPageH * sc });
		auto turn = [&](int dir) {
			if (v.to >= 0) return;
			const int ni = v.i + dir * 2;
			if (ni < 0 || ni >= n) return;
			v.to = ni; v.t = 0;
			Audio::Take("flip_", .45f, .08f);   // the page turning
		};
		if (ImGui::IsItemClicked()) turn(ImGui::GetIO().MousePos.x > spine ? 1 : -1);
		if (keys) {
			if (ImGui::IsKeyPressed(ImGuiKey_RightArrow)) turn(1);
			if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow)) turn(-1);
		}
		// the pager: ‹ Pages 2–3 of 10 ›  and  Page [  ]
		const float fh = ImGui::GetFrameHeight();
		{   // centred under the spread
			const int  last0 = std::min(n, v.i + 2);
			char       lab[48];
			if (last0 > v.i + 1) std::snprintf(lab, sizeof lab, T("Pages %d-%d of %d"), v.i + 1, last0, n); else std::snprintf(lab, sizeof lab, T("Page %d of %d"), v.i + 1, n);
			const auto& st = ImGui::GetStyle();
			const float pagerW = fh * 2 + ImGui::CalcTextSize(lab).x + st.ItemSpacing.x * 2 + 36 + ImGui::CalcTextSize(T("Page")).x + st.ItemSpacing.x + 56;
			ImGui::SetCursorScreenPos({ o.x + pw - pagerW / 2, o.y + kPageH * sc + 16 });
		}
		ImGui::BeginDisabled(v.i <= 0 || v.to >= 0);
		if (ImGui::Button("<", { fh, fh })) turn(-1);
		ImGui::EndDisabled();
		ImGui::SameLine();
		const int last = std::min(n, v.i + 2);
		ImGui::AlignTextToFramePadding();
		if (last > v.i + 1) ImGui::TextDisabled(T("Pages %d-%d of %d"), v.i + 1, last, n);
		else ImGui::TextDisabled(T("Page %d of %d"), v.i + 1, n);
		ImGui::SameLine();
		ImGui::BeginDisabled(v.i + 2 >= n || v.to >= 0);
		if (ImGui::Button(">", { fh, fh })) turn(1);
		ImGui::EndDisabled();
		ImGui::SameLine(0, 36);
		ImGui::AlignTextToFramePadding();
		ImGui::TextDisabled("%s", T("Page"));
		ImGui::SameLine();
		ImGui::SetNextItemWidth(56);
		if (ImGui::InputText("##jump", v.jump, n > 99 ? 4 : 3, ImGuiInputTextFlags_CharsDecimal | ImGuiInputTextFlags_EnterReturnsTrue)) {
			const int p = std::atoi(v.jump);
			if (p >= 1 && p <= n) { v.i = (p - 1) & ~1; v.to = -1; }
			v.jump[0] = 0;
		}
	}
}
