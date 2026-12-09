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
	bool LauncherOpen();                      // Hearthhub: open on the desk as the menu key does; false when it can't now
	void SetMenuKeyEnabled(bool on);          // false while Hearthhub's launcher has the menu key (it then only closes)
	bool MenuKeyEnabled();
	void SetMenuKey(std::uint32_t dik);
	std::uint32_t GetMenuKey();
	void SaveMenuKey(std::uint32_t dik);      // sets it and writes Hearthquill.ini [General] iMenuKey
	void StartBind();                         // the next key pressed (menu open) becomes the menu key; Esc cancels
	void CancelBind();
	bool IsBinding();
	std::string KeyName(std::uint32_t dik);
	void SetLab(bool on);                     // the print run's scene up (src/lab) or gone
	void BackSize(float& w, float& h);        // the back buffer's size

	struct Fonts { ImFont* ui = nullptr; ImFont* uiBig = nullptr; ImFont* head = nullptr; ImFont* headBig = nullptr; ImFont* book = nullptr; ImFont* bookItalic = nullptr; };
	const Fonts& GetFonts();
	// the print run's interface, as Hearthenchant and Hearthedging draw theirs: Barlow Condensed at their 1080p sizes,
	// scaled with the screen (UiScale)
	struct RunFonts { ImFont *g13 = nullptr, *g15 = nullptr, *g16 = nullptr, *g17 = nullptr, *g18 = nullptr, *g19 = nullptr, *g21 = nullptr, *g30 = nullptr, *g46 = nullptr; };
	const RunFonts& GetRunFonts();
	float UiScale();
	// a PNG under Data\SKSE\Plugins\Hearthquill (render thread; cached; null if missing)
	ID3D11ShaderResourceView* Texture(const std::string& relPath, int* w = nullptr, int* h = nullptr);
}
