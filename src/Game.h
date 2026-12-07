#pragma once
// Player gold, vanilla materials and time.
namespace hq::game
{
	int   Gold();
	void  TakeGold(int n);
	void  GiveGold(int n);
	int   Count(RE::FormID skyrimEsmId);             // vanilla item count in the player's inventory
	void  TakeItem(RE::FormID skyrimEsmId, int n);
	void  GiveItem(RE::FormID skyrimEsmId, int n);
	void  Give(RE::TESBoundObject* obj, int n);
	void  TakeAll(RE::TESBoundObject* obj);           // every copy the player carries
	int   CountOf(RE::TESBoundObject* obj);           // how many the player carries
	float DaysPassed();
}
