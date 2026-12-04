#pragma once
// The calls the shared scene makes on its mod's overlay, answered by Hearthquill's (src/Overlay.cpp).
namespace Overlay
{
	void SetOpen(bool a_open);                       // the scene's menu opened or closed
	void ScreenSize(float& a_w, float& a_h);         // the back buffer's size
	void OnMenuDisplay();                            // the scene menu's turn to draw (Hearthquill draws in Present)
	int  SehFilter(EXCEPTION_POINTERS* a_info, const char* a_where);
}
