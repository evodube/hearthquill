#include "PressRig.h"

#include "BookPool.h"

namespace hq::press
{
	namespace
	{
		constexpr float kDeg = 3.14159265f / 180.f;
		RE::NiMatrix3 RotZ(float a) { RE::NiMatrix3 m; const float c = std::cos(a), s = std::sin(a);
			m.entry[0][0] = c; m.entry[0][1] = -s; m.entry[0][2] = 0; m.entry[1][0] = s; m.entry[1][1] = c; m.entry[1][2] = 0;
			m.entry[2][0] = 0; m.entry[2][1] = 0; m.entry[2][2] = 1; return m; }
		RE::NiMatrix3 RotY(float a) { RE::NiMatrix3 m; const float c = std::cos(a), s = std::sin(a);
			m.entry[0][0] = c; m.entry[0][1] = 0; m.entry[0][2] = s; m.entry[1][0] = 0; m.entry[1][1] = 1; m.entry[1][2] = 0;
			m.entry[2][0] = -s; m.entry[2][1] = 0; m.entry[2][2] = c; return m; }
		RE::NiAVObject* Find(RE::NiAVObject* root, const char* name) { return root ? root->GetObjectByName(RE::BSFixedString(name)) : nullptr; }
	}

	RE::FormID PlaceNearPlayer()
	{
		auto* base = RE::TESDataHandler::GetSingleton()->LookupForm<RE::TESObjectACTI>(pool::kPress, pool::kPlugin);
		auto* pc = RE::PlayerCharacter::GetSingleton();
		if (!base || !pc) { logger::error("press: {} missing", base ? "player" : "the press form"); return 0; }
		// 200 units ahead, facing the player, on the player's floor height: made there in one go (it was placed on the
		// player and then moved and turned, while its 3D was still loading)
		const float yaw = pc->GetAngleZ();
		RE::NiPoint3 pos = pc->GetPosition();
		pos.x += std::sin(yaw) * 200.f;
		pos.y += std::cos(yaw) * 200.f;
		const RE::NiPoint3 rot{ 0.f, 0.f, yaw + 3.14159265f };
		logger::info("press: placing at ({:.0f}, {:.0f}, {:.0f}) in {:08X}", pos.x, pos.y, pos.z, pc->GetParentCell() ? pc->GetParentCell()->GetFormID() : 0);
		auto h = RE::TESDataHandler::GetSingleton()->CreateReferenceAtLocation(base, pos, rot, pc->GetParentCell(), pc->GetWorldspace(), nullptr, nullptr, RE::ObjectRefHandle(), true, true);   // persistent: it stays where it was set down
		auto ref = h.get();
		if (!ref) { logger::error("press: the game didn't make the reference"); return 0; }
		logger::info("press: placed {:08X}", ref->GetFormID());
		return ref->GetFormID();
	}

	bool Rig::Bind(RE::TESObjectREFR* ref)
	{
		root = ref ? ref->Get3D() : nullptr;
		if (!root) return false;
		carriage = Find(root, "HQ_Carriage"); lever = Find(root, "HQ_Lever"); screw = Find(root, "HQ_Screw");
		platen = Find(root, "HQ_Platen"); tympan = Find(root, "HQ_Tympan"); frisket = Find(root, "HQ_Frisket");
		sheet = Find(root, "HQ_Sheet"); sheetBlank = Find(root, "HQ_SheetBlank"); sheetPrinted = Find(root, "HQ_SheetPrinted");
		if (!carriage || !lever || !screw || !platen || !tympan || !frisket || !sheet) return false;
		carX = carriage->local.translate.x;
		platenZ = platen->local.translate.z;
		return true;
	}

	void Rig::SetBed(float in01) { carriage->local.translate.x = carX - kBedX * std::clamp(in01, 0.f, 1.f); }

	void Rig::SetPull(float p)
	{
		p = std::clamp(p, 0.f, 1.f);
		const auto r = RotZ(p * kBarMaxDeg * kDeg);
		lever->local.rotate = r;
		screw->local.rotate = r;
		platen->local.translate.z = platenZ - (std::min(1.f, p / kGoldLo) * kPlatenTravel + std::max(0.f, p - kGoldLo) * 1.2f);
	}

	void Rig::SetFold(float t, float f) { tympan->local.rotate = RotY(t * kDeg); frisket->local.rotate = RotY(f * kDeg); }

	void Rig::ShowSheet(bool shown, bool printed)
	{
		sheet->SetAppCulled(!shown);
		if (sheetBlank) sheetBlank->SetAppCulled(printed);
		if (sheetPrinted) sheetPrinted->SetAppCulled(!printed);
	}

	void Rig::Update()
	{
		RE::NiUpdateData u;
		root->Update(u);
	}
}
