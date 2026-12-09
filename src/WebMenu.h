#pragma once
// The menu as a Magelight UI page (data/Magelight/Hearthquill/views/menu, the Dear Diary look), when Magelight UI is
// installed; without it the ImGui menu (Menu.cpp) opens instead. The page keeps the same state the ImGui menu does and
// sends it back the same way (sync::FromPage); the print run still plays in its own scene.
#include <string>
#include <string_view>

namespace hq::webmenu
{
	void Startup();                       // kDataLoaded: register with Magelight, make the page
	bool Available();                     // Magelight is there and the page loaded
	void Open(std::string_view tab);      // any thread
	void Close();
	bool IsOpen();                        // open, or asked to open
	void SetResult(const std::string& r); // the last print run, for the Print tab
}
