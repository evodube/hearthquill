#include "TypeFace.h"

#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "third_party/stb_truetype.h"

#include <cwctype>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <unordered_map>

namespace hq::typeface
{
	namespace
	{
		struct Font { std::vector<unsigned char> data; stbtt_fontinfo info{}; };
		std::vector<Font>                        g_fonts;
		bool                                     g_loaded = false;
		std::unordered_map<char32_t, Bitmap>     g_cache;
		std::mutex                               g_mtx;

		void LoadFonts()
		{
			g_loaded = true;
			wchar_t win[MAX_PATH]{};
			if (!GetWindowsDirectoryW(win, MAX_PATH)) return;
			const auto dir = std::filesystem::path(win) / L"Fonts";
			// CJK first (they have Latin too), then the wide Western ones
			for (const wchar_t* f : { L"msyh.ttc", L"msyh.ttf", L"simsun.ttc", L"YuGothM.ttc", L"meiryo.ttc", L"msgothic.ttc", L"malgun.ttf", L"msjh.ttc", L"segoeui.ttf", L"arial.ttf" }) {
				std::ifstream in(dir / f, std::ios::binary);
				if (!in) continue;
				Font font;
				font.data.assign(std::istreambuf_iterator<char>(in), {});
				const int off = stbtt_GetFontOffsetForIndex(font.data.data(), 0);
				if (off < 0) continue;
				g_fonts.push_back(std::move(font));
				auto& b = g_fonts.back();
				if (!stbtt_InitFont(&b.info, b.data.data(), off)) { g_fonts.pop_back(); continue; }
				logger::info("type: letters past A-Z from {}", std::filesystem::path(f).string());
			}
		}
	}

	bool IsCJK(char32_t c)
	{
		return (c >= 0x2E80 && c <= 0x2FDF) || (c >= 0x3040 && c <= 0x30FF) || (c >= 0x3100 && c <= 0x31BF) || (c >= 0x31F0 && c <= 0x31FF) ||
		       (c >= 0x3400 && c <= 0x4DBF) || (c >= 0x4E00 && c <= 0x9FFF) || (c >= 0xAC00 && c <= 0xD7AF) || (c >= 0xF900 && c <= 0xFAFF) ||
		       (c >= 0x20000 && c <= 0x2FA1F) || (c >= 0x1100 && c <= 0x11FF) || (c >= 0x3130 && c <= 0x318F);
	}

	char32_t Upper(char32_t c)
	{
		if (c >= 0x10000) return c;
		wchar_t w = static_cast<wchar_t>(c);
		CharUpperBuffW(&w, 1);   // (Windows' own, by Unicode: the C library's only knows a-z)
		return w;
	}

	bool IsLetter(char32_t c) { return c < 0x10000 ? IsCharAlphaW(static_cast<wchar_t>(c)) != FALSE : IsCJK(c); }

	const Bitmap* Get(char32_t cp)
	{
		std::lock_guard lk(g_mtx);
		if (auto it = g_cache.find(cp); it != g_cache.end()) return it->second.w ? &it->second : nullptr;
		if (!g_loaded) LoadFonts();
		Bitmap bm;
		for (auto& f : g_fonts) {
			if (!stbtt_FindGlyphIndex(&f.info, static_cast<int>(cp))) continue;
			const float sc = stbtt_ScaleForPixelHeight(&f.info, 64.f);
			int w = 0, h = 0, xo = 0, yo = 0;
			unsigned char* px = stbtt_GetCodepointBitmap(&f.info, sc, sc, static_cast<int>(cp), &w, &h, &xo, &yo);
			if (px && w > 0 && h > 0) { bm.w = w; bm.h = h; bm.a.assign(px, px + w * h); }
			if (px) stbtt_FreeBitmap(px, nullptr);
			if (bm.w) break;
		}
		auto& slot = g_cache[cp] = std::move(bm);
		return slot.w ? &slot : nullptr;
	}
}
