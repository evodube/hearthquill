#pragma once
// The HTML UI layer that runs preview/index.html in game. Tabs: desk, preview, bind, lib, print.
// Bridge.h lists what the page calls; the host forwards those calls to hq::bridge::Call.
namespace hq::ui
{
	bool Init();                       // load the page in the HTML layer (kDataLoaded)
	void Open(std::string_view tab);   // show the menu on a tab; pauses the game like the vanilla menus
}
