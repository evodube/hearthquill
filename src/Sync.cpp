#include "Sync.h"

#include "BookPool.h"
#include "Game.h"
#include "PressRig.h"
#include "State.h"

#include <nlohmann/json.hpp>

namespace hq::sync
{
	using json = nlohmann::json;
	using namespace rules;

	namespace
	{
		json Live(State& st, json& page)
		{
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
}
