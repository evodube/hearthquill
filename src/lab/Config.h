#pragma once
// What the shared scene reads from its mod's settings (Hearthedging's Config): Hearthquill sets its own camera for each
// step, so these stay at the scene's defaults.
namespace Config
{
	struct Values { float zoom = 1.0f, tiltDeg = 40.0f, mouseSpeed = 1.0f; bool logInput = false; };
	inline const Values& Get() { static Values v; return v; }
}
