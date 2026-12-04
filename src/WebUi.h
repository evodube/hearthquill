#pragma once
// The menu: the preview page (Data\Magelight\Hearthquill\views\menu\index.html, built by tools/make_ingame.py) drawn by
// Magelight UI (Data\SKSE\Plugins\Magelight.dll, 1.5.0 or newer), over the paused game.
namespace hq::webui
{
	void Startup();                    // kDataLoaded: register with Magelight, load the page (hidden)
	void Open(std::string_view tab);   // desk, prev, bind, lib, print
	void Close();
	bool IsOpen();
	void SaveLoaded();                 // a save loaded or a new game: the page boots again next time it opens
}
