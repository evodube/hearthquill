#include "BookText.h"

#include "BookPool.h"

#include <MinHook.h>

namespace hq::booktext
{
	namespace
	{
		// RE::BookMenu::OpenMenu_Impl: every path that opens a book ends here with the text already fetched
		using Open_t = void (*)(const RE::BSString&, const RE::ExtraDataList*, RE::TESObjectREFR*, RE::TESObjectBOOK*,
			const RE::NiPoint3&, const RE::NiMatrix3&, float, bool);
		Open_t g_open = nullptr;

		// the game's book pages (a Flash text field over the book's fonts) lay text over text when it meets a character its
		// font has no shape for - pasted text's curly quotes, long dashes, tabs, no-break and zero-width spaces (the box
		// in "Concept Art \u25A1 Credits"). Those are turned into the plain ones the game's own books use; letters of any
		// language are left alone (Chinese, Japanese, Korean games have the fonts for theirs)
		std::string ForGame(const std::string& in)
		{
			std::string out;
			out.reserve(in.size());
			for (std::size_t i = 0; i < in.size();) {
				const unsigned char c = static_cast<unsigned char>(in[i]);
				if (c < 0x80) {
					if (c == '\r') { ++i; continue; }
					out += c == '\t' ? ' ' : (c < 0x20 && c != '\n') ? ' ' : static_cast<char>(c);
					++i;
					continue;
				}
				const int n = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 1;
				char32_t cp = n == 1 ? 0xFFFD : c & (0x7F >> n);
				for (int k = 1; k < n && i + k < in.size(); ++k) cp = (cp << 6) | (static_cast<unsigned char>(in[i + k]) & 0x3F);
				const std::string_view raw(in.data() + i, std::min<std::size_t>(n, in.size() - i));
				i += n;
				switch (cp) {
				case 0x2018: case 0x2019: case 0x201A: case 0x201B: case 0x2032: case 0x00B4: out += '\''; break;
				case 0x201C: case 0x201D: case 0x201E: case 0x201F: case 0x2033: case 0x00AB: case 0x00BB: out += '"'; break;
				case 0x2010: case 0x2011: case 0x2012: case 0x2013: case 0x2212: out += '-'; break;
				case 0x2014: case 0x2015: out += " - "; break;
				case 0x2026: out += "..."; break;
				case 0x2022: case 0x00B7: case 0x2027: case 0x25AA: case 0x25CF: out += '*'; break;
				case 0x00A0: case 0x2002: case 0x2003: case 0x2004: case 0x2005: case 0x2006: case 0x2007: case 0x2008: case 0x2009: case 0x200A: case 0x202F: case 0x205F: case 0x3000:
					out += ' '; break;
				case 0x2028: case 0x2029: out += '\n'; break;
				case 0x200B: case 0x200C: case 0x200D: case 0x200E: case 0x200F: case 0x2060: case 0xFEFF: case 0x00AD: case 0xFFFD: break;   // (nothing to see)
				default:
					if (cp >= 0xE000 && cp <= 0xF8FF) break;           // (private use: no font has it)
					if (cp >= 0x1F000) break;                          // (emoji and the like)
					out.append(raw);
				}
			}
			return out;
		}

		void Open(const RE::BSString& a_text, const RE::ExtraDataList* a_xl, RE::TESObjectREFR* a_ref, RE::TESObjectBOOK* a_book,
			const RE::NiPoint3& a_pos, const RE::NiMatrix3& a_rot, float a_scale, bool a_default)
		{
			if (const auto* b = pool::BookFor(a_book)) {
				const std::string clean = ForGame(b->text);
				RE::BSString text(clean.c_str());
				return g_open(text, a_xl, a_ref, a_book, a_pos, a_rot, a_scale, a_default);
			}
			return g_open(a_text, a_xl, a_ref, a_book, a_pos, a_rot, a_scale, a_default);
		}
	}

	bool Install()
	{
		const REL::Relocation<std::uintptr_t> target{ RELOCATION_ID(50122, 51053) };
		if (const auto st = MH_Initialize(); st != MH_OK && st != MH_ERROR_ALREADY_INITIALIZED) return false;
		auto* addr = reinterpret_cast<void*>(target.address());
		if (MH_CreateHook(addr, reinterpret_cast<void*>(&Open), reinterpret_cast<void**>(&g_open)) != MH_OK ||
			MH_EnableHook(addr) != MH_OK) {
			logger::error("BookMenu hook failed");
			return false;
		}
		logger::info("BookMenu hook installed");
		return true;
	}
}
