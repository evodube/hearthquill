#pragma once
// The menu window drawn with ImGui on top of the game (the game's Present), as Hearthsworn's classic ledger is.
// No other mod needed. Input reaches it through the game's own input dispatch, and the game gets none while it's open.
struct ID3D11ShaderResourceView;
struct ImFont;

namespace hq::overlay
{
	bool Install();                    // kDataLoaded: Present hook + input hook
	void Open(std::string_view tab);   // any thread
	void Close();                      // any thread
	bool IsOpen();
	void SetMenuKey(std::uint32_t dik);
	void SetLab(bool on);                     // the print run's scene up (src/lab) or gone
	void BackSize(float& w, float& h);        // the back buffer's size

	struct Fonts { ImFont* ui = nullptr; ImFont* uiBig = nullptr; ImFont* head = nullptr; ImFont* headBig = nullptr; ImFont* book = nullptr; ImFont* bookItalic = nullptr; };
	const Fonts& GetFonts();
	// a PNG under Data\SKSE\Plugins\Hearthquill (render thread; cached; null if missing)
	ID3D11ShaderResourceView* Texture(const std::string& relPath, int* w = nullptr, int* h = nullptr);
}
