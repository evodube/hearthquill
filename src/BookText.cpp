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

		void Open(const RE::BSString& a_text, const RE::ExtraDataList* a_xl, RE::TESObjectREFR* a_ref, RE::TESObjectBOOK* a_book,
			const RE::NiPoint3& a_pos, const RE::NiMatrix3& a_rot, float a_scale, bool a_default)
		{
			if (const auto* b = pool::BookFor(a_book)) {
				RE::BSString text(b->text.c_str());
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
