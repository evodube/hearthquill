#include "Bridge.h"

#include "BookPool.h"
#include "Game.h"
#include "PressRig.h"
#include "State.h"

#include <algorithm>
#include <cmath>

namespace hq::bridge
{
	using namespace rules;

	namespace
	{
		json Err(std::string m) { return { { "ok", false }, { "error", std::move(m) } }; }

		void WeekTick(State& st)
		{
			// the preview's "Wait a week": in game, the market week rolls over every 7 days
			const float now = game::DaysPassed();
			if (now - st.weekStart >= 7.f) {
				for (auto& [t, s] : st.sales) s.week = 0;
				st.weekStart = now - std::fmod(now - st.weekStart, 7.f);
			}
		}

		json DraftJson(const Draft& d)
		{
			return { { "id", d.id }, { "title", d.title }, { "author", d.author }, { "text", d.text }, { "cover", d.cover }, { "dye", d.dye } };
		}

		Draft DraftFrom(const json& a)
		{
			Draft d;
			d.title = a.value("title", "");
			d.author = a.value("author", "");
			d.text = a.value("text", "").substr(0, kMaxChars);
			d.cover = a.value<std::uint8_t>("cover", 0);
			d.dye = a.value<std::uint8_t>("dye", 0);
			return d;
		}
	}

	json Call(std::string_view fn, const json& a)
	{
		auto& st = GetState();
		WeekTick(st);

		if (fn == "state") {
			json j;
			j["drafts"] = json::array();
			for (auto& d : st.drafts) j["drafts"].push_back(DraftJson(d));
			j["lib"] = json::array();
			for (auto& b : st.library) { auto x = DraftJson(b); x["pages"] = b.pages; x["slot"] = b.slot; j["lib"].push_back(x); }
			j["stock"] = json::array();
			for (auto& k : st.stock) j["stock"].push_back({ { "book", k.book }, { "grade", GradeName(k.grade) }, { "n", k.n } });
			j["sold"] = json::object();
			j["everSold"] = json::object();
			for (auto& [t, s] : st.sales) { j["sold"][t] = s.week; j["everSold"][t] = s.ever; }
			j["xp"] = st.xp;
			j["gold"] = game::Gold();
			j["press"] = st.pressOwned;
			j["inv"] = json::object();
			for (auto& it : kItems) j["inv"][it.key] = game::Count(it.formID);
			return j;
		}
		if (fn == "saveDraft") {
			const auto id = a.value<std::uint32_t>("id", 0);
			auto d = DraftFrom(a);
			for (auto& x : st.drafts)
				if (id && x.id == id) { d.id = id; x = d; return { { "id", id } }; }
			d.id = st.nextId++;
			st.drafts.push_back(d);
			return { { "id", d.id } };
		}
		if (fn == "deleteDraft") {
			const auto id = a.value<std::uint32_t>("id", 0);
			std::erase_if(st.drafts, [&](auto& d) { return d.id == id; });
			return { { "ok", true } };
		}
		if (fn == "bind") {
			Book b;
			static_cast<Draft&>(b) = DraftFrom(a);
			if (b.title.empty()) b.title = "Untitled";
			if (b.author.empty()) b.author = "Anonymous";
			if (VisibleLength(b.text) < kMinChars) return Err("Write something first.");
			b.slot = static_cast<std::int16_t>(st.FreeSlot());
			if (b.slot < 0) return Err("All 250 book slots are used.");
			b.pages = static_cast<std::uint16_t>(std::max(1, a.value("pages", 1)));
			b.id = st.nextId++;
			if (auto draft = a.value<std::uint32_t>("draftId", 0))   // it's a finished book now
				std::erase_if(st.drafts, [&](auto& d) { return d.id == draft; });
			st.library.push_back(b);
			pool::Apply(b);
			game::Give(pool::Form(b.slot), 1);   // the bound original goes to the player
			return { { "ok", true }, { "slot", b.slot } };
		}
		if (fn == "buyMaterial") {
			const auto key = a.value("key", "");
			const int  n = a.value("count", 0);
			for (auto& it : kItems)
				if (key == it.key && n > 0) {
					if (game::Gold() < n * it.value) return Err("Not enough gold.");
					game::TakeGold(n * it.value);
					game::GiveItem(it.formID, n);
					return { { "ok", true } };
				}
			return Err("Unknown item.");
		}
		if (fn == "buyPress") {
			if (st.pressOwned) return { { "ok", true } };
			if (game::Gold() < kPressCost) return Err("You need 1,000 gold.");
			game::TakeGold(kPressCost);
			st.pressOwned = true;
			st.pressRef = press::PlaceNearPlayer();
			return { { "ok", true } };
		}
		if (fn == "finishRun") {
			const auto id = a.value<std::uint32_t>("book", 0);
			const int  n = a.value("n", 1);
			auto*      b = st.FindBook(id);
			if (!b || n < 1) return Err("No such book.");
			const auto sc = a.value("scores", std::vector<double>{});
			if (sc.size() != 4) return Err("Bad scores.");
			const double avg = (sc[0] + sc[1] + sc[2] + sc[3]) / 4;
			const Grade  g = GradeOf(avg);
			const Needs  nd = NeedsFor(b->pages, n);
			const int    take[5] = { nd.paper, nd.ink, nd.charcoal, nd.strips, nd.leather };
			for (int i = 0; i < 5; ++i)
				if (game::Count(kItems[i].formID) < take[i]) return Err(std::string("Not enough ") + kItems[i].name + ".");
			for (int i = 0; i < 5; ++i) game::TakeItem(kItems[i].formID, take[i]);
			auto ex = std::ranges::find_if(st.stock, [&](auto& s) { return s.book == id && s.grade == g; });
			if (ex != st.stock.end()) ex->n += n; else st.stock.push_back({ id, g, n });
			return { { "grade", GradeName(g) }, { "avg", avg }, { "value", BookValue(VisibleLength(b->text), LevelOf(st.xp), g) } };
		}
		if (fn == "sell") {
			const auto i = a.value<std::size_t>("stack", 0);
			if (i >= st.stock.size()) return Err("Nothing to sell.");
			auto& s = st.stock[i];
			const int n = std::clamp(a.value("n", 1), 1, s.n);
			auto*     b = st.FindBook(s.book);
			if (!b) return Err("No such book.");
			const int before = LevelOf(st.xp);
			const auto r = Sell(VisibleLength(b->text), s.grade, n, st.xp, st.sales[b->title]);
			game::GiveGold(static_cast<int>(r.gold));
			s.n -= n;
			if (s.n <= 0) st.stock.erase(st.stock.begin() + static_cast<std::ptrdiff_t>(i));
			const bool up = LevelOf(st.xp) > before;
			if (up) pool::ApplyAll();   // books are worth more now
			return { { "gold", r.gold }, { "xp", r.xp }, { "levelUp", up }, { "level", LevelOf(st.xp) } };
		}
		return Err("Unknown call.");
	}
}
