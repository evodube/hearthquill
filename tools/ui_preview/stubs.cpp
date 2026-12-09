#include "PCH.h"
#include <imgui.h>
#include "Overlay.h"
#include "Audio.h"
#include "BookPool.h"
#include "Print.h"
#include "Sync.h"
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
#include <unordered_map>
#include <fstream>
#include <sstream>
struct Img { int w, h; std::vector<unsigned char> px; };
std::unordered_map<std::string, Img*> g_imgs;
extern std::string g_dataDir;
extern std::string g_sample;
namespace hq::overlay {
	Fonts g_f; RunFonts g_r;
	const Fonts& GetFonts() { return g_f; }
	const RunFonts& GetRunFonts() { return g_r; }
	float UiScale() { return .8f; }
	ID3D11ShaderResourceView* Texture(const std::string& rel, int* w, int* h) {
		auto it = g_imgs.find(rel);
		if (it == g_imgs.end()) {
			int x, y, n; unsigned char* d = stbi_load((g_dataDir + "/" + rel).c_str(), &x, &y, &n, 4);
			Img* im = nullptr;
			if (d) { im = new Img{ x, y, std::vector<unsigned char>(d, d + x * y * 4) }; stbi_image_free(d); }
			it = g_imgs.emplace(rel, im).first;
		}
		if (!it->second) return nullptr;
		if (w) *w = it->second->w; if (h) *h = it->second->h;
		return reinterpret_cast<ID3D11ShaderResourceView*>(it->second);
	}
	bool Install() { return true; } void Open(std::string_view) {} void Close() {} bool IsOpen() { return true; }
	void SetMenuKey(std::uint32_t) {} void SetLab(bool) {} void BackSize(float& w, float& h) { w = 1920; h = 1080; }
}
namespace Audio {
	bool Ready() { return true; } void Play(const Voice&) {} void Take(const std::string&, float, float, float) {} int Count(const std::string&) { return 1; }
	void SetLoop(const std::string&, float, float) {} bool LoadGame(const std::string&, const char*) { return true; } void StopAll() {}
	float DefaultVolume(int) { return .8f; } float GetVolume(int) { return .8f; } void SetVolume(int, float, bool) {} void LoadGold() {} void Gold(bool, float) {}
	void SetMuted(bool) {} void SetPaused(bool) {} bool Muted() { return false; } double Now() { return 0; }
}
namespace hq::pool { const char* CoverModel(std::uint8_t, std::uint8_t) { return "Clutter\\Books\\BasicBook01.nif"; } }
namespace hq::print { void Start(int, int, int) {} bool Running() { return false; } }
namespace hq::sync { std::string ForPage() { return g_sample; } void FromPage(std::string_view) {} }
