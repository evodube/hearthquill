#pragma once
// Hearthhub (evodube/hearthhub): one key opens a launcher listing the mods that joined. With it installed, Hearthquill
// joins (its writing desk) and the menu key is switched off for opening (memory only) while it's in the launcher.
// Without Hearthhub nothing changes.
namespace hq::hub
{
	void Register();     // kPostLoad
	void KeyChanged();   // the menu key was changed: Hearthhub's settings show its new name
}
