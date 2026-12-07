#include "Game.h"

namespace hq::game
{
	namespace
	{
		RE::TESBoundObject* Esm(RE::FormID id) { return RE::TESForm::LookupByID<RE::TESBoundObject>(id); }   // Skyrim.esm: index 00
		RE::TESBoundObject* GoldForm() { return Esm(0x0000000F); }
		RE::PlayerCharacter* P() { return RE::PlayerCharacter::GetSingleton(); }
	}

	int CountOf(RE::TESBoundObject* o)
	{
		if (!o || !P()) return 0;
		auto inv = P()->GetInventoryCounts([o](RE::TESBoundObject& x) { return &x == o; });
		auto it = inv.find(o);
		return it == inv.end() ? 0 : it->second;
	}

	int   Gold() { return CountOf(GoldForm()); }
	void  TakeGold(int n) { if (n > 0) P()->RemoveItem(GoldForm(), n, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr); }
	void  GiveGold(int n) { if (n > 0) P()->AddObjectToContainer(GoldForm(), nullptr, n, nullptr); }
	int   Count(RE::FormID id) { return CountOf(Esm(id)); }
	void  TakeItem(RE::FormID id, int n) { if (auto* o = Esm(id); o && n > 0) P()->RemoveItem(o, n, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr); }
	void  GiveItem(RE::FormID id, int n) { Give(Esm(id), n); }
	void  Give(RE::TESBoundObject* o, int n) { if (o && n > 0) P()->AddObjectToContainer(o, nullptr, n, nullptr); }
	void  TakeAll(RE::TESBoundObject* o) { if (const int n = o ? CountOf(o) : 0; n > 0) P()->RemoveItem(o, n, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr); }
	float DaysPassed() { auto* c = RE::Calendar::GetSingleton(); return c ? c->GetDaysPassed() : 0.f; }
}
