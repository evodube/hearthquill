#include "State.h"

namespace hq
{
	State& GetState()
	{
		static State s;
		return s;
	}

	Book* State::FindBook(std::uint32_t id)
	{
		for (auto& b : library)
			if (b.id == id) return &b;
		return nullptr;
	}

	int State::FreeSlot() const
	{
		std::vector<bool> used(rules::kPoolSize, false);
		for (auto& b : library)
			if (b.slot >= 0 && b.slot < rules::kPoolSize) used[b.slot] = true;
		for (int i = 0; i < rules::kPoolSize; ++i)
			if (!used[i]) return i;
		return -1;   // all 250 bound: the cap
	}
}
