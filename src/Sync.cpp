#include "Sync.h"

#include "BookPool.h"
#include "Game.h"
#include "PressRig.h"
#include "State.h"

#include <nlohmann/json.hpp>

#include <map>

namespace hq::sync
{
	using json = nlohmann::json;
	using namespace rules;

	namespace
	{
		rules::Grade GradeFromName(const std::string& g) { return g == "Fine" ? rules::Grade::Fine : g == "Smudged" ? rules::Grade::Smudged : rules::Grade::Good; }

		// the form a book's copies of a grade are, given one if it has none yet (written on its lib entry in the page)
		RE::TESObjectBOOK* EnsureGradeForm(State& st, json& page, std::size_t i, rules::Grade g)
		{
			if (auto* f = pool::GradeForm(i, g)) return f;
			if (g == rules::Grade::Good || !page["lib"].is_array() || i >= page["lib"].size()) return nullptr;
			const int slot = st.FreeSlot();
			if (slot < 0) { logger::error("no pool slot left for a {} copy of book {}", rules::GradeName(g), i + 1); return nullptr; }
			page["lib"][i][g == rules::Grade::Fine ? "slotFine" : "slotSmudged"] = slot;
			st.page = page.dump();
			st.Parse();
			pool::Apply(i);
			return pool::GradeForm(i, g);
		}

		json Live(State& st, json& page)
		{
			// the printed copies are books in the player's pack: older saves kept them in the menu - given over once
			if (!page.value("stockInPack", false)) {
				page["stockInPack"] = true;
				if (page["stock"].is_array()) {
					st.page = page.dump(); st.Parse();
					for (auto& s2 : page["stock"]) {
						const int bi = s2.value("book", -1), n = s2.value("n", 0);
						if (bi < 0 || n <= 0) continue;
						if (auto* f = EnsureGradeForm(st, page, static_cast<std::size_t>(bi), GradeFromName(s2.value("grade", "Good")))) game::Give(f, n);
					}
					logger::info("printed copies moved from the menu into the pack");
				}
			}
			// the market week: the preview's "Wait a week" in game days
			const float now = game::DaysPassed();
			if (st.weekStart <= 0.f) st.weekStart = now;
			if (now - st.weekStart >= 7.f) {
				page["sold"] = json::object();
				st.weekStart = now - std::fmod(now - st.weekStart, 7.f);
			}
			json live;
			live["gold"] = game::Gold();
			live["inv"] = json::object();
			for (auto& it : kItems) live["inv"][it.key] = game::Count(it.formID);
			live["press"] = st.pressOwned;
			live["sold"] = page.value("sold", json::object());
			// the copies in the pack, by book and grade (the menu lists them; merchants buy them)
			live["stock"] = json::array();
			for (std::size_t i = 0; i < st.lib.size(); ++i)
				for (const auto g : { rules::Grade::Fine, rules::Grade::Good, rules::Grade::Smudged })
					if (auto* f = pool::GradeForm(i, g))
						if (const int n = game::CountOf(f); n > 0) live["stock"].push_back({ { "book", i }, { "grade", rules::GradeName(g) }, { "n", n } });
			live["stockInPack"] = true;
			st.pageGold = live["gold"].get<int>();
			st.pageInv.clear();
			for (auto& it : kItems) st.pageInv[it.key] = live["inv"][it.key].get<int>();
			return live;
		}

		std::string PlayerName()
		{
			auto* pc = RE::PlayerCharacter::GetSingleton();
			const char* n = pc ? pc->GetName() : nullptr;
			return n && *n ? n : "Dragonborn";
		}
	}

	std::string ForPage()
	{
		auto& st = GetState();
		json page = st.page.empty() ? json::object() : json::parse(st.page, nullptr, false);
		if (page.is_discarded() || !page.is_object()) page = json::object();
		if (!page.contains("text")) {   // a new save: an empty desk, no samples
			page = { { "title", "" }, { "author", PlayerName() }, { "text", "" }, { "cover", 0 }, { "dye", 0 },
				{ "lib", json::array() }, { "drafts", json::array() }, { "cur", nullptr }, { "stock", json::array() },
				{ "xp", 0 }, { "sold", json::object() }, { "everSold", json::object() } };
		}
		page.update(Live(st, page));
		st.page = page.dump();
		st.Parse();
		pool::ApplyAll();   // the books' values as they stand now (a new market week, a level)
		return st.page;
	}

	std::string Refresh()
	{
		auto& st = GetState();
		json page = json::parse(st.page.empty() ? "{}" : st.page, nullptr, false);
		if (page.is_discarded()) page = json::object();
		auto live = Live(st, page);
		page.update(live);
		st.page = page.dump();
		return live.dump();
	}

	void FromPage(std::string_view text)
	{
		auto& st = GetState();
		json j = json::parse(text, nullptr, false);
		if (j.is_discarded() || !j.is_object()) {
			logger::warn("menu sent state that isn't JSON");
			return;
		}
		// gold: what the page spent or earned (materials bought, the press, books sold)
		if (const int g = j.value("gold", st.pageGold); g != st.pageGold) {
			const int d = g - st.pageGold;
			if (d > 0) game::GiveGold(d); else game::TakeGold(std::min(-d, game::Gold()));
			st.pageGold = g;
		}
		// vanilla materials: bought from the menu, used up by a print run
		if (auto inv = j.find("inv"); inv != j.end() && inv->is_object())
			for (auto& it : kItems) {
				const int n = inv->value(it.key, st.pageInv[it.key]);
				const int d = n - st.pageInv[it.key];
				if (d > 0) game::GiveItem(it.formID, d);
				else if (d < 0) game::TakeItem(it.formID, std::min(-d, game::Count(it.formID)));
				st.pageInv[it.key] = n;
			}
		// the press, bought for 1,000g
		// the press, bought for 1,000g: owned, and used from the menu (nothing is set down in the world)
		if (j.value("press", false) && !st.pressOwned) st.pressOwned = true;
		// books deleted in the library: their slot retired (never reused, since copies sold or dropped keep its name),
		// and the copies the player carries taken away
		if (!j.contains("retired") || !j["retired"].is_array()) j["retired"] = st.retired;   // (the menu doesn't carry them)
		if (auto del = j.find("libDeleted"); del != j.end() && del->is_array()) {
			auto& ret = j["retired"]; if (!ret.is_array()) ret = json::array();
			for (auto& v : *del) {
				const int k = v.is_number_integer() ? v.get<int>() : -1;
				if (k < 0 || k >= static_cast<int>(st.slots.size())) continue;
				const int slot = st.slots[k];
				if (slot >= 0) { game::TakeAll(pool::Form(slot)); ret.push_back(slot); logger::info("deleted the book in slot {}", slot + 1); }
				if (k < static_cast<int>(st.lib.size()))   // its Fine and Smudged copies too
					for (auto s : { st.lib[k].slotFine, st.lib[k].slotSmudged })
						if (s >= 0) { game::TakeAll(pool::Form(s)); ret.push_back(s); }
				st.slots.erase(st.slots.begin() + k);
			}
			j.erase("libDeleted");
		}
		const int levelBefore = LevelOf(st.xp);
		st.page = j.dump();
		st.Parse();
		// newly bound books: a pool form each, and the bound original to the player
		for (std::size_t i = st.slots.size(); i < st.lib.size(); ++i) {
			const int slot = st.FreeSlot();
			st.slots.push_back(static_cast<std::int16_t>(slot));
			if (slot < 0) { logger::error("bound book {} but all 250 slots are used", i + 1); continue; }
			pool::Apply(i);
			game::Give(pool::Form(slot), 1);
			logger::info("bound \"{}\" into slot {}", st.lib[i].title, slot + 1);
		}
		if (LevelOf(st.xp) != levelBefore) pool::ApplyAll();   // books are worth more now
	}

	void GiveCopies(int libIndex, const char* grade, int n)
	{
		auto& st = GetState();
		json page = json::parse(st.page.empty() ? "{}" : st.page, nullptr, false);
		if (page.is_discarded() || libIndex < 0 || n <= 0) return;
		st.Parse();
		if (auto* f = EnsureGradeForm(st, page, static_cast<std::size_t>(libIndex), GradeFromName(grade))) {
			pool::Apply(static_cast<std::size_t>(libIndex));
			game::Give(f, n);
			logger::info("{} {} cop{} of book {} to the pack", n, grade, n == 1 ? "y" : "ies", libIndex + 1);
		}
	}

	namespace
	{
		// a printed copy leaving the pack while bartering is a copy sold: it counts at once for the title's market week
		// (what the next copies fetch), and goes on the merchant's shelf for a day - then townsfolk have bought it and
		// read it (CheckReaders), and that's where reputation comes from
		struct Sales : RE::BSTEventSink<RE::TESContainerChangedEvent>
		{
			RE::BSEventNotifyControl ProcessEvent(const RE::TESContainerChangedEvent* e, RE::BSTEventSource<RE::TESContainerChangedEvent>*) override
			{
				if (!e || e->oldContainer != 0x14 || e->newContainer == 0 || e->newContainer == 0x14 || e->itemCount <= 0) return RE::BSEventNotifyControl::kContinue;
				auto* ui = RE::UI::GetSingleton();
				if (!ui || !ui->IsMenuOpen(RE::BarterMenu::MENU_NAME)) return RE::BSEventNotifyControl::kContinue;
				auto* book = RE::TESForm::LookupByID<RE::TESObjectBOOK>(e->baseObj);
				std::size_t i; rules::Grade g;
				if (!book || !pool::Which(book, i, g)) return RE::BSEventNotifyControl::kContinue;
				auto& st = GetState();
				json page = json::parse(st.page.empty() ? "{}" : st.page, nullptr, false);
				if (page.is_discarded() || i >= st.lib.size()) return RE::BSEventNotifyControl::kContinue;
				const std::string title = st.lib[i].title;
				page["sold"][title] = (page["sold"].is_object() ? page["sold"].value(title, 0) : 0) + e->itemCount;
				// where: the town the player is in (the merchant's)
				std::string where;
				if (auto* pc = RE::PlayerCharacter::GetSingleton())
					if (auto* loc = pc->GetCurrentLocation()) {
						auto* l = loc;
						while (l && l->parentLoc && !l->HasKeywordString("LocTypeCity") && !l->HasKeywordString("LocTypeTown") && !l->HasKeywordString("LocTypeSettlement")) l = l->parentLoc;
						if (l && l->GetName() && *l->GetName()) where = l->GetName();
					}
				// the merchant: one of your booksellers now (better prices with them as your reputation grows)
				if (auto* mtm = RE::MenuTopicManager::GetSingleton())
					if (auto sp = mtm->speaker.get())
						if (auto* a = sp->As<RE::Actor>()) pool::JoinBooksellers(a);
				if (!page["readers"].is_array()) page["readers"] = json::array();
				page["readers"].push_back({ { "ref", e->newContainer }, { "form", book->GetFormID() }, { "n", e->itemCount }, { "day", game::DaysPassed() }, { "where", where } });
				st.page = page.dump();
				st.Parse();
				pool::Apply(i);   // this title: a little less, the market filling
				logger::info("sold {} {} cop{} of \"{}\" in {}: on the shelf a day", e->itemCount, rules::GradeName(g), e->itemCount == 1 ? "y" : "ies", title, where.empty() ? "?" : where);
				return RE::BSEventNotifyControl::kContinue;
			}
		};
	}

	void CheckReaders()
	{
		auto& st = GetState();
		if (st.page.empty()) return;
		json page = json::parse(st.page, nullptr, false);
		if (page.is_discarded() || !page["readers"].is_array() || page["readers"].empty()) return;
		const float now = game::DaysPassed();
		const int   before = rules::LevelOf(page.value("xp", 0));
		json keep = json::array();
		const std::size_t had = page["readers"].size();
		double gained = 0, speech = 0;
		std::map<std::string, std::pair<int, std::string>> told;   // title -> copies read, where
		for (auto& r : page["readers"]) {
			if (now - r.value("day", now) < 1.0f) { keep.push_back(r); continue; }
			auto* book = RE::TESForm::LookupByID<RE::TESObjectBOOK>(r.value("form", 0u));
			auto* ref = RE::TESForm::LookupByID<RE::TESObjectREFR>(r.value("ref", 0u));
			std::size_t i; rules::Grade g;
			if (!book || !ref || !pool::Which(book, i, g) || i >= st.lib.size()) continue;
			// what's still on the shelf (copies bought back aren't read)
			int have = 0;
			{
				auto inv = ref->GetInventoryCounts([book](RE::TESBoundObject& x) { return &x == book; });
				if (auto it = inv.find(book); it != inv.end()) have = it->second;
			}
			const int n = std::min(have, r.value("n", 0));
			if (n <= 0) continue;
			ref->RemoveItem(book, n, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
			const auto& b = st.lib[i];
			const int firstRead = page["everRead"].is_object() ? page["everRead"].value(b.title, 0) : 0;
			double rep = n * rules::Renown(b.effChars, g);
			if (firstRead == 0) rep += 5 * rules::Craft(rules::VisibleText(b.text));   // a new title talked about
			page["everRead"][b.title] = firstRead + n;
			// a title brings at most kTitleRep in all: once everyone who'd read it has, more copies are just sales
			const double had = page["titleRep"].is_object() ? page["titleRep"].value(b.title, 0.0) : 0.0;
			const double full = rep;
			rep = std::clamp(rules::kTitleRep - had, 0.0, rep);
			// Speech XP for each copy read, while the title still has readers to win over (none once it's at its cap)
			if (full > 0) speech += n * rules::ReadSpeechXp(before, static_cast<double>(book->value)) * (rep / full);
			page["titleRep"][b.title] = had + rep;
			gained += rep;
			auto& t = told[b.title]; t.first += n; if (t.second.empty()) t.second = r.value("where", "");
		}
		page["readers"] = keep;
		if (keep.size() == had) return;   // nothing due yet
		const double frac = page.value("xpFrac", 0.0) + gained;
		const int    whole = static_cast<int>(std::floor(frac));
		page["xp"] = page.value("xp", 0) + whole;
		page["xpFrac"] = frac - whole;
		st.page = page.dump();
		st.Parse();
		if (rules::LevelOf(st.xp) != before) pool::ApplyAll();
		if (speech > 0)
			if (auto* pc = RE::PlayerCharacter::GetSingleton()) {
				pc->AddSkillExperience(RE::ActorValue::kSpeech, static_cast<float>(speech));
				logger::info("readers: +{:.1f} Speech XP", speech);
			}
		for (auto& [title, t] : told) {
			const std::string msg = t.second.empty()
				? (t.first == 1 ? F("Word spreads: 1 reader took home \"%s\"", title.c_str()) : F("Word spreads: %d readers took home \"%s\"", t.first, title.c_str()))
				: (t.first == 1 ? F("Word spreads in %s: 1 reader took home \"%s\"", t.second.c_str(), title.c_str())
				                : F("Word spreads in %s: %d readers took home \"%s\"", t.second.c_str(), t.first, title.c_str()));
			RE::SendHUDMessage::ShowHUDMessage(msg.c_str());
			logger::info("{} (+{:.1f} reputation)", msg, gained);
		}
		if (rules::LevelOf(st.xp) > before) RE::SendHUDMessage::ShowHUDMessage(F("You're now a %s: your books are worth more, and your booksellers trade on better terms", T(rules::kLevelName[rules::LevelOf(st.xp)])).c_str());
	}

	void InstallSales()
	{
		static Sales s;
		if (auto* h = RE::ScriptEventSourceHolder::GetSingleton()) h->AddEventSink<RE::TESContainerChangedEvent>(&s);
	}

	void Rejudge(bool on)
	{
		rules::SetJudging(on);
		const auto ini = (std::filesystem::current_path() / "Data\\SKSE\\Plugins\\Hearthquill.ini").string();
		WritePrivateProfileStringA("General", "bJudgeWriting", on ? "1" : "0", ini.c_str());
		auto& st = GetState();
		for (auto& L : st.lib) L.effChars = rules::EffortChars(rules::VisibleText(L.text), L.eff);
		pool::ApplyAll();
		logger::info("judge the writing: {}", on ? "on" : "off (every book counts as written in full)");
	}
}
