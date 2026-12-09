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

		// each cover's inventory art: the STAT (INAM) the game shows in the inventory and opens in the book menu. A book
		// without one shows the last item's model in the inventory and crashes the book menu. Taken from the vanilla books
		// that use the same world mesh (Skyrim.esm's own preferred: book cover mods give each book its own)
		std::array<RE::TESObjectSTAT*, kCovers.size()> g_art{};

		std::string Norm(std::string_view a)
		{
			std::string s(a);
			for (auto& ch : s) ch = ch == '/' ? '\\' : static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
			if (s.starts_with("meshes\\")) s.erase(0, 7);
			return s;
		}

		void FindArt(RE::TESDataHandler* dh)
		{
			RE::TESObjectSTAT* any = nullptr;
			bool anyEsm = false;
			std::array<bool, kCovers.size()> esm{};
			for (auto* b : dh->GetFormArray<RE::TESObjectBOOK>()) {
				if (!b || !b->inventoryModel || b->IsNoteScroll()) continue;
				const auto* file = b->GetFile(0);
				if (file && file->GetFilename() == kPlugin) continue;
				const bool fromEsm = file && file->GetFilename() == "Skyrim.esm" && b->inventoryModel->GetFile(0) &&
				                     b->inventoryModel->GetFile(0)->GetFilename() == "Skyrim.esm";
				if (!any || (fromEsm && !anyEsm)) { any = b->inventoryModel; anyEsm = fromEsm; }
				const auto m = Norm(b->GetModel() ? b->GetModel() : "");
				for (std::size_t c = 0; c < kCovers.size(); ++c)
					if (m == Norm(kCovers[c]) && (!g_art[c] || (fromEsm && !esm[c]))) { g_art[c] = b->inventoryModel; esm[c] = fromEsm; }
			}
			for (std::size_t c = 0; c < kCovers.size(); ++c) {
				if (!g_art[c]) g_art[c] = g_art[0] ? g_art[0] : any;
				logger::info("cover {} inventory art: {:08X} {}", kCoverIds[c], g_art[c] ? g_art[c]->GetFormID() : 0,
					g_art[c] && g_art[c]->GetModel() ? g_art[c]->GetModel() : "(none)");
			}
		}

		// a dyed cover's own inventory art: Hearthquill.esp's STAT 0xB00 + cover * 5 + (dye - 1) (esp/gen_esp.py), the
		// vanilla inventory mesh with the dyed cover texture
		std::array<std::array<RE::TESObjectSTAT*, kDyes.size()>, kCovers.size()> g_dyedArt{};

		void FindDyedArt(RE::TESDataHandler* dh)
		{
			int n = 0;
			for (std::size_t c = 0; c < kCovers.size(); ++c)
				for (std::size_t d = 1; d < kDyes.size(); ++d)
					if ((g_dyedArt[c][d] = dh->LookupForm<RE::TESObjectSTAT>(static_cast<RE::FormID>(0xB00 + c * 5 + (d - 1)), kPlugin))) ++n;
			logger::info("dyed inventory art: {} of {}", n, kCovers.size() * (kDyes.size() - 1));
		}

		RE::TESObjectSTAT* ArtFor(std::uint8_t cover, std::uint8_t dye = 0)
		{
			cover = cover < g_art.size() ? cover : 0;
			if (dye > 0 && dye < kDyes.size() && g_dyedArt[cover][dye]) return g_dyedArt[cover][dye];
			return g_art[cover];
		}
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
		FindArt(dh);
		FindDyedArt(dh);
		for (auto* f : g_forms) {
			f->inventoryModel = ArtFor(0);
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
			const std::string name = g == rules::Grade::Good ? b.title : F("%s (%s)", b.title.c_str(), T(rules::GradeName(g)));
			form->fullName = name.c_str();
			form->SetModel(CoverModel(b.cover, b.dye));
			if (auto* art = ArtFor(b.cover, b.dye)) form->inventoryModel = art;
			form->value = static_cast<std::int32_t>(std::max<long long>(1, rules::JsRound(static_cast<double>(rules::BookValue(vis, level, g)) * sat)));
		}
	}

	void ApplyAll()
	{
		for (int i = 0; i < rules::kPoolSize; ++i)
			if (g_forms[i]) {
				g_forms[i]->fullName = "Unbound Manuscript";
				g_forms[i]->SetModel(kCovers[0]);
				if (auto* art = ArtFor(0)) g_forms[i]->inventoryModel = art;
			}
		for (std::size_t i = 0; i < GetState().slots.size(); ++i) Apply(i);
		SyncBookseller();
	}

	// Bookseller's Friend (Hearthquill.esp's hidden perk): on the player, and its level global kept to the reputation
	// level - merchants in HQ_Booksellers (the ones who've bought your books) trade on better terms as it rises
	void SyncBookseller()
	{
		auto* dh = RE::TESDataHandler::GetSingleton();
		auto* pc = RE::PlayerCharacter::GetSingleton();
		if (!dh || !pc) return;
		if (auto* g = dh->LookupForm<RE::TESGlobal>(0xA11, kPlugin)) g->value = static_cast<float>(rules::LevelOf(GetState().xp));
		if (auto* perk = dh->LookupForm<RE::BGSPerk>(0xA10, kPlugin); perk && !pc->HasPerk(perk)) pc->AddPerk(perk);
	}

	void JoinBooksellers(RE::Actor* merchant)
	{
		auto* dh = RE::TESDataHandler::GetSingleton();
		if (!dh || !merchant) return;
		if (auto* f = dh->LookupForm<RE::TESFaction>(0xA12, kPlugin); f && !merchant->IsInFaction(f)) {
			merchant->AddToFaction(f, 0);
			logger::info("{} now sells your books: better prices with them as your name grows", merchant->GetName());
		}
	}
}
