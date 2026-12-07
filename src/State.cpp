#include "State.h"

#include <nlohmann/json.hpp>

namespace hq
{
	State& GetState()
	{
		static State s;
		return s;
	}

	void State::Clear()
	{
		const auto g = gen;
		*this = State{};
		gen = g + 1;
	}

	void State::Parse()
	{
		lib.clear();
		sold.clear();
		xp = 0;
		if (page.empty()) return;
		const auto j = nlohmann::json::parse(page, nullptr, false);
		if (j.is_discarded()) return;
		xp = j.value("xp", 0);
		if (auto it = j.find("sold"); it != j.end() && it->is_object())
			for (auto& [k, v] : it->items()) if (v.is_number_integer()) sold[k] = v.get<int>();
		retired.clear();
		if (auto it = j.find("retired"); it != j.end() && it->is_array())
			for (auto& v : *it) if (v.is_number_integer()) retired.push_back(static_cast<std::int16_t>(v.get<int>()));
		if (auto it = j.find("lib"); it != j.end() && it->is_array())
			for (auto& b : *it) {
				lib.push_back({ b.value("title", "Untitled"), b.value("author", ""), b.value("text", ""),
					static_cast<std::uint8_t>(b.value("cover", 0)), static_cast<std::uint8_t>(b.value("dye", 0)),
					static_cast<std::int16_t>(b.value("slotFine", -1)), static_cast<std::int16_t>(b.value("slotSmudged", -1)) });
				auto& L = lib.back();
				if (auto e = b.find("eff"); e != b.end() && e->is_object()) L.eff = { e->value("typed", 0.0), e->value("pasted", 0.0), e->value("secs", 0.0) };
				L.effChars = rules::EffortChars(rules::VisibleText(L.text), L.eff);
			}
	}

	int State::FreeSlot() const
	{
		std::vector<bool> used(rules::kPoolSize, false);
		for (auto s : slots)
			if (s >= 0 && s < rules::kPoolSize) used[s] = true;
		for (auto s : retired)
			if (s >= 0 && s < rules::kPoolSize) used[s] = true;
		for (const auto& b : lib)
			for (auto s : { b.slotFine, b.slotSmudged })
				if (s >= 0 && s < rules::kPoolSize) used[s] = true;
		for (int i = 0; i < rules::kPoolSize; ++i)
			if (!used[i]) return i;
		return -1;
	}
}
