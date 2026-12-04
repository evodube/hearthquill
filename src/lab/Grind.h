#pragma once
// The scene's menu ticks the work every frame and aborts it if the menu goes away: here, the print run (src/Print.cpp).
namespace Grind
{
	void Tick(float a_dt);   // main thread, every frame the scene's menu is up
	void Abort();
}
