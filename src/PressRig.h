#pragma once
// Drives the press NIF (HQ_Press.nif) the way the preview's P3 module moves its parts. Node names and
// pivots come from the Blender file; every number here is the preview's.
#include <algorithm>
#include <cmath>

namespace hq::press
{
	inline constexpr float kBedX = 86.9f;        // carriage runs in along -x by this much (fully in, both pulls)
	inline constexpr float kPlatenTravel = 6.9f; // platen comes straight down, never turns
	inline constexpr float kBarMaxDeg = 27.f;    // bar swing cap: the cheek is at 30 degrees
	inline constexpr float kGoldLo = .66f, kGoldHi = .80f;   // release band on the pull
	inline constexpr float kTympanDeg = -136.f, kFrisketDeg = -134.f;

	RE::FormID PlaceNearPlayer();                // the bought press, set down in front of the player

	struct Rig
	{
		bool  Bind(RE::TESObjectREFR* ref);      // finds HQ_Carriage, HQ_Lever ... on the loaded 3D
		void  SetBed(float in01);                // 0 out on the rails, 1 fully under the platen
		void  SetPull(float p);                  // bar/screw angle p*27 deg; platen min(1,p/.66)*6.9 + max(0,p-.66)*1.2
		void  SetFold(float tympanDeg, float frisketDeg);
		void  ShowSheet(bool shown, bool printed);
		void  Update();

		RE::NiAVObject *root = nullptr, *carriage = nullptr, *lever = nullptr, *screw = nullptr, *platen = nullptr,
		               *tympan = nullptr, *frisket = nullptr, *sheet = nullptr, *sheetBlank = nullptr, *sheetPrinted = nullptr;
		float carX = 0, platenZ = 0;
	};

	// the preview's pull scoring for one release at p (0..1); a pull to the end tears the paper (10)
	inline float PullScore(float p, bool torn)
	{
		const float mid = (kGoldLo + kGoldHi) / 2, hw = (kGoldHi - kGoldLo) / 2, d = std::abs(p - mid);
		return torn ? 10.f : d <= hw ? 100.f - d / hw * 25.f : std::max(0.f, 75.f - (d - hw) * 420.f);
	}
}
