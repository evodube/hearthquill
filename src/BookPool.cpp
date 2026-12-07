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
		// plain books, whatever the plugin says: the book merchants' keyword on them, never the spell tomes' (spell tome
		// mods read a book with that keyword as teaching a spell, and crash on one that teaches none), no spell taught
		RE::BGSKeyword *book = nullptr, *tome = nullptr;
		for (auto* k : dh->GetFormArray<RE::BGSKeyword>()) {
			if (!k || !k->GetFormEditorID()) continue;
			const std::string_view id = k->GetFormEditorID();
			if (id == "VendorItemBook") book = k;
			else if (id == "VendorItemSpellTome") tome = k;
		}
		for (auto* f : g_forms) {
			if (tome) f->RemoveKeyword(tome);
			if (book && !f->HasKeyword(book)) f->AddKeyword(book);
			f->data.flags.reset(RE::OBJ_BOOK::Flag::kTeachesSpell, RE::OBJ_BOOK::Flag::kAdvancesActorValue);
			f->data.type = RE::OBJ_BOOK::Type::kBookTome;
			f->data.teaches.actorValueToAdvance = RE::ActorValue::kNone;
		}
		logger::info("book pool ready: {} forms (merchants' book keyword {}, spell tome keyword {})", rules::kPoolSize,
			book ? std::format("{:08X}", book->GetFormID()) : "not found", tome ? std::format("{:08X}", tome->GetFormID()) : "not found");
		return true;
	}

	RE::TESObjectBOOK* Form(int slot) { return slot >= 0 && slot < rules::kPoolSize ? g_forms[slot] : nullptr; }

	bool Which(const RE::TESObjectBOOK* form, std::size_t& libIndex, rules::Grade& grade)
	{
		if (!form) return false;
		const auto& st = GetState();
		for (std::size_t i = 0; i < st.slots.size() && i < st.lib.size(); ++i) {
			if (Form(st.slots[i]) == form) { libIndex = i; grade = rules::Grade::Good; return true; }
			if (st.lib[i].slotFine >= 0 && Form(st.lib[i].slotFine) == form) { libIndex = i; grade = rules::Grade::Fine; return true; }
			if (st.lib[i].slotSmudged >= 0 && Form(st.lib[i].slotSmudged) == form) { libIndex = i; grade = rules::Grade::Smudged; return true; }
		}
		return false;
	}

	RE::TESObjectBOOK* GradeForm(std::size_t i, rules::Grade g)
	{
		const auto& st = GetState();
		if (i >= st.slots.size() || i >= st.lib.size()) return nullptr;
		return Form(g == rules::Grade::Fine ? st.lib[i].slotFine : g == rules::Grade::Smudged ? st.lib[i].slotSmudged : st.slots[i]);
	}

	const LibBook* BookFor(const RE::TESObjectBOOK* form)
	{
		std::size_t i; rules::Grade g;
		return Which(form, i, g) ? &GetState().lib[i] : nullptr;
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
		// worth its grade's value, less as the week's market for the title fills (merchants pay their share of it)
		const int    level = rules::LevelOf(st.xp);
		const auto   sold = st.sold.find(b.title);
		const double sat = rules::SaleFactor(sold == st.sold.end() ? 0 : sold->second, level);
		const auto   vis = static_cast<std::size_t>(b.effChars);   // (its length as written: the effort behind it)
		for (const auto g : { rules::Grade::Good, rules::Grade::Fine, rules::Grade::Smudged }) {
			auto* form = GradeForm(i, g);
			if (!form) continue;
			const std::string name = g == rules::Grade::Good ? b.title : b.title + " (" + rules::GradeName(g) + ")";
			form->fullName = name.c_str();
			form->SetModel(CoverModel(b.cover, b.dye));
			form->value = static_cast<std::int32_t>(std::max<long long>(1, rules::JsRound(static_cast<double>(rules::BookValue(vis, level, g)) * sat)));
		}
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
