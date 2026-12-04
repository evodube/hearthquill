#include "BookPool.h"

namespace hq::pool
{
	namespace
	{
		std::array<RE::TESObjectBOOK*, rules::kPoolSize> g_forms{};

		// the preview's COVERS, same order (vanilla meshes)
		constexpr std::array<const char*, 9> kCovers{ "Clutter\\Books\\BasicBook01.nif", "Clutter\\Books\\Book02LowPoly02.nif",
			"Clutter\\Books\\Book02LowPoly.nif", "Clutter\\Books\\BasicBook03.nif", "Clutter\\Books\\BasicBook04.nif",
			"Clutter\\Books\\BasicBook05.nif", "Clutter\\Books\\BasicBook06.nif", "Clutter\\Books\\BasicBook07.nif",
			"Clutter\\Books\\Book02MG03LowPoly.nif" };
		constexpr std::array<const char*, 9> kCoverIds{ "basicbook01", "book02lowpoly02", "book02lowpoly", "basicbook03",
			"basicbook04", "basicbook05", "basicbook06", "basicbook07", "book02mg03lowpoly" };
		// the preview's DYES after "Original": shipped as recoloured copies of each cover mesh + texture
		constexpr std::array<const char*, 6> kDyes{ "", "oxblood", "forest", "midnight", "ebony", "saddle" };
	}

	bool Init()
	{
		auto* dh = RE::TESDataHandler::GetSingleton();
		for (int i = 0; i < rules::kPoolSize; ++i) {
			g_forms[i] = dh->LookupForm<RE::TESObjectBOOK>(kFirstBook + i, kPlugin);
			if (!g_forms[i]) {
				logger::error("Hearthquill.esp book {} missing: is the plugin enabled?", i + 1);
				return false;
			}
		}
		logger::info("book pool ready: {} forms", rules::kPoolSize);
		return true;
	}

	RE::TESObjectBOOK* Form(int slot) { return slot >= 0 && slot < rules::kPoolSize ? g_forms[slot] : nullptr; }

	const LibBook* BookFor(const RE::TESObjectBOOK* form)
	{
		if (!form) return nullptr;
		const auto& st = GetState();
		for (std::size_t i = 0; i < st.slots.size() && i < st.lib.size(); ++i)
			if (Form(st.slots[i]) == form) return &st.lib[i];
		return nullptr;
	}

	const char* CoverModel(std::uint8_t cover, std::uint8_t dye)
	{
		static std::string buf;
		cover = cover < kCovers.size() ? cover : 0;
		if (dye == 0 || dye >= kDyes.size()) return kCovers[cover];
		buf = std::string("Hearthquill\\Covers\\") + kCoverIds[cover] + "_" + kDyes[dye] + ".nif";
		return buf.c_str();
	}

	void Apply(std::size_t i)
	{
		const auto& st = GetState();
		if (i >= st.slots.size() || i >= st.lib.size()) return;
		auto* f = Form(st.slots[i]);
		if (!f) return;
		const auto& b = st.lib[i];
		f->fullName = b.title.c_str();
		f->SetModel(CoverModel(b.cover, b.dye));
		f->value = static_cast<std::int32_t>(rules::BookValue(rules::VisibleLength(b.text), rules::LevelOf(st.xp), rules::Grade::Good));
	}

	void ApplyAll()
	{
		for (int i = 0; i < rules::kPoolSize; ++i)
			if (g_forms[i]) {
				g_forms[i]->fullName = "Unbound Manuscript";
				g_forms[i]->SetModel(kCovers[0]);
			}
		for (std::size_t i = 0; i < GetState().slots.size(); ++i) Apply(i);
	}
}
