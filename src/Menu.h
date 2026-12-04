#pragma once
// The Hearthquill menu, drawn natively with ImGui: the preview's tabs, layout, wording and actions (preview/index.html),
// working on the same state object the preview keeps (Sync.cpp applies each change to the game).
namespace hq::menu
{
	void OnOpen(std::string_view tab);   // render thread
	void OnClose();
	bool Draw();                         // render thread, every frame while open; false = close
}
