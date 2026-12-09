// Hearthquill - write, bind, print and sell books. Audio adapted from Hearthenchant (same author).
// Copyright (C) 2026 evodube. GPL-3.0 (LICENSE.txt).
#include "Audio.h"

// CommonLib targets Windows 7; XAudio2 2.8+ needs 8 or later in its header. We load the DLL ourselves (see Init).
#pragma push_macro("_WIN32_WINNT")
#undef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#include <cctype>
#include <xaudio2.h>
#pragma pop_macro("_WIN32_WINNT")

namespace Audio
{
	namespace
	{
		constexpr UINT32 kRate = 48000;
		constexpr int    kVoices = 24;
		constexpr float  kMaster = 1.6f;

		IXAudio2*               g_xa = nullptr;
		IXAudio2MasteringVoice* g_master = nullptr;
		UINT32                  g_outChannels = 2;
		IXAudio2SourceVoice*    g_pool[kVoices]{};
		bool                    g_tried = false, g_ok = false;
		std::atomic<bool>       g_muted = false;
		std::recursive_mutex    g_mtx;
		std::unordered_map<std::string, std::vector<std::int16_t>> g_bank;

		struct Loop
		{
			IXAudio2SourceVoice* voice = nullptr;
			float                vol = 0.0f;
		};
		std::unordered_map<std::string, Loop> g_loops;

		bool ReadWav(const std::filesystem::path& a_path, std::vector<std::int16_t>& a_out)
		{
			std::ifstream f(a_path, std::ios::binary);
			if (!f) {
				return false;
			}
			std::vector<char> b((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
			if (b.size() < 44 || std::memcmp(b.data(), "RIFF", 4) != 0 || std::memcmp(b.data() + 8, "WAVE", 4) != 0) {
				return false;
			}
			std::size_t p = 12;
			while (p + 8 <= b.size()) {
				std::uint32_t len = 0;
				std::memcpy(&len, b.data() + p + 4, 4);
				if (std::memcmp(b.data() + p, "data", 4) == 0) {
					const std::size_t n = (std::min<std::size_t>)(len, b.size() - p - 8) / 2;
					a_out.resize(n);
					std::memcpy(a_out.data(), b.data() + p + 8, n * 2);
					return true;
				}
				p += 8 + len + (len & 1);
			}
			return false;
		}

		// A WAV's PCM as our bank keeps it: mono, 16-bit, 48 kHz (the game's own come at their own rates, some stereo)
		bool DecodeWav(const char* a_b, std::size_t a_n, std::vector<std::int16_t>& a_out)
		{
			if (a_n < 44 || std::memcmp(a_b, "RIFF", 4) != 0 || std::memcmp(a_b + 8, "WAVE", 4) != 0) {
				return false;
			}
			std::uint16_t fmt = 0, ch = 0, bits = 0;
			std::uint32_t rate = 0;
			const char*   data = nullptr;
			std::uint32_t dataLen = 0;
			std::size_t   p = 12;
			while (p + 8 <= a_n) {
				std::uint32_t len = 0;
				std::memcpy(&len, a_b + p + 4, 4);
				if (std::memcmp(a_b + p, "fmt ", 4) == 0 && len >= 16) {
					std::memcpy(&fmt, a_b + p + 8, 2);
					std::memcpy(&ch, a_b + p + 10, 2);
					std::memcpy(&rate, a_b + p + 12, 4);
					std::memcpy(&bits, a_b + p + 22, 2);
				} else if (std::memcmp(a_b + p, "data", 4) == 0) {
					data = a_b + p + 8;
					dataLen = static_cast<std::uint32_t>((std::min<std::size_t>)(len, a_n - p - 8));
					break;
				}
				p += 8 + len + (len & 1);
			}
			if (!data || (fmt != 1 && fmt != 0xFFFE) || bits != 16 || ch == 0 || rate == 0) {
				return false;
			}
			const std::size_t frames = dataLen / (2u * ch);
			std::vector<float> mono(frames);
			for (std::size_t i = 0; i < frames; ++i) {
				float sum = 0;
				for (std::uint16_t c = 0; c < ch; ++c) {
					std::int16_t v;
					std::memcpy(&v, data + (i * ch + c) * 2, 2);
					sum += v;
				}
				mono[i] = sum / ch;
			}
			const double step = static_cast<double>(rate) / kRate;
			const std::size_t n = static_cast<std::size_t>(frames / step);
			a_out.resize(n);
			for (std::size_t i = 0; i < n; ++i) {
				const double      f = i * step;
				const std::size_t k = static_cast<std::size_t>(f);
				const float       a = mono[(std::min)(k, frames - 1)], b = mono[(std::min)(k + 1, frames - 1)];
				a_out[i] = static_cast<std::int16_t>(std::clamp(a + (b - a) * static_cast<float>(f - k), -32768.0f, 32767.0f));
			}
			return n > 0;
		}

		WAVEFORMATEX Format()
		{
			WAVEFORMATEX wf{};
			wf.wFormatTag = WAVE_FORMAT_PCM;
			wf.nChannels = 1;
			wf.nSamplesPerSec = kRate;
			wf.wBitsPerSample = 16;
			wf.nBlockAlign = 2;
			wf.nAvgBytesPerSec = kRate * 2;
			return wf;
		}

		void SetPan(IXAudio2SourceVoice* a_v, float a_pan)
		{
			const float a = (std::clamp(a_pan, -1.0f, 1.0f) + 1.0f) * 0.25f * 3.14159265f;
			float       m[8]{};
			m[0] = std::cos(a);
			if (g_outChannels > 1) {
				m[1] = std::sin(a);
			} else {
				m[0] = 1.0f;
			}
			a_v->SetOutputMatrix(g_master, 1, (std::min)(g_outChannels, 8u), m);
		}

		bool Init()
		{
			if (g_tried) {
				return g_ok;
			}
			g_tried = true;
			const std::filesystem::path dir = "Data\\SKSE\\Plugins\\Hearthquill\\Sounds";
			std::error_code             ec;
			for (const auto& e : std::filesystem::directory_iterator(dir, ec)) {
				if (e.path().extension() == ".wav") {
					std::vector<std::int16_t> pcm;
					if (ReadWav(e.path(), pcm)) {
						g_bank.emplace(e.path().stem().string(), std::move(pcm));
					}
				}
			}
			if (g_bank.empty()) {
				spdlog::warn("Sounds: none found in {} - the lab will be silent", dir.string());
				return false;
			}
			::CoInitializeEx(nullptr, COINIT_MULTITHREADED);
			// XAudio2 2.9 ships with Windows 10 and 11 (2.8 with Windows 8); loaded by hand so either works
			using create_t = HRESULT(__stdcall*)(IXAudio2**, UINT32, UINT32);
			create_t create = nullptr;
			for (const char* dll : { "xaudio2_9.dll", "xaudio2_8.dll" }) {
				if (HMODULE h = ::LoadLibraryA(dll)) {
					create = reinterpret_cast<create_t>(::GetProcAddress(h, "XAudio2Create"));
					if (create) {
						spdlog::info("Sounds: using {}", dll);
						break;
					}
				}
			}
			if (!create || FAILED(create(&g_xa, 0, 0x00000001)) || !g_xa) {
				spdlog::warn("Sounds: XAudio2 couldn't start - the lab will be silent");
				return false;
			}
			if (FAILED(g_xa->CreateMasteringVoice(&g_master)) || !g_master) {
				spdlog::warn("Sounds: no audio device - the lab will be silent");
				return false;
			}
			XAUDIO2_VOICE_DETAILS md{};
			g_master->GetVoiceDetails(&md);
			g_outChannels = md.InputChannels;
			const auto wf = Format();
			for (auto& v : g_pool) {
				g_xa->CreateSourceVoice(&v, &wf, XAUDIO2_VOICE_USEFILTER, 2.0f);
			}
			g_ok = true;
			spdlog::info("Sounds: {} loaded, {} output channels", g_bank.size(), g_outChannels);
			return true;
		}

		// the Sound tab's sliders (0..1; to start: Master 50%, Printing press 70%, the others 80%), kept in Hearthquill.ini [Sound]; at 80% a sound plays as loud as
		// it was made to (.6 of the bank's level), and turned up to 100% about half again as loud
		const std::string kIni = (std::filesystem::current_path() / "Data\\SKSE\\Plugins\\Hearthquill.ini").string();   // (a bare relative path means C:\\Windows to the profile API)
		const char*           kGroups[] = { "Master", "Press", "Binding", "Menu" };
		constexpr float       kDefault[4] = { .5f, .7f, .8f, .8f };
		std::atomic<float>    g_vol[4] = { .5f, .7f, .8f, .8f };
		bool                  g_volRead = false;
		void ReadVolumes()
		{
			if (g_volRead) return;
			g_volRead = true;
			for (int i = 0; i < 4; ++i) {
				char buf[32]{};
				GetPrivateProfileStringA("Sound", (std::string("f") + kGroups[i]).c_str(), std::to_string(kDefault[i]).c_str(), buf, sizeof buf, kIni.c_str());
				g_vol[i] = std::clamp(static_cast<float>(std::atof(buf)), 0.f, 1.f);
			}
		}
		int Group(const std::string& a_name)
		{
			for (const char* p : { "creak_", "press_", "carriage_", "latch_", "paper_", "loop_roller" })
				if (a_name.starts_with(p)) return 1;
			for (const char* p : { "coins_", "gold_", "flip_", "bookopen_" })
				if (a_name.starts_with(p)) return 3;
			return 2;   // the binding bench: awl, needle, snips, paste, leather, the block, the finished book
		}
		float Level(const std::string& a_name)
		{
			ReadVolumes();
			return .9375f * g_vol[0] * g_vol[Group(a_name)];   // both at 80%: .6
		}
	}

	bool Ready()
	{
		std::lock_guard lk(g_mtx);
		return Init();
	}

	double Now()
	{
		static const auto t0 = std::chrono::steady_clock::now();
		return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
	}

	int Count(const std::string& a_prefix)
	{
		std::lock_guard lk(g_mtx);
		Init();
		int n = 0;
		while (g_bank.contains(a_prefix + std::to_string(n))) {
			++n;
		}
		return n;
	}

	void Play(const Voice& a_voice)
	{
		std::lock_guard lk(g_mtx);
		if (!Init()) {
			return;
		}
		const float vol = g_muted ? 0.0f : a_voice.volume * kMaster * Level(a_voice.name);
		if (vol <= 0.0001f) {
			return;
		}
		auto it = g_bank.find(a_voice.name);
		if (it == g_bank.end()) {
			return;
		}
		IXAudio2SourceVoice* voice = nullptr;
		for (auto* v : g_pool) {
			XAUDIO2_VOICE_STATE st{};
			if (v) {
				v->GetState(&st, XAUDIO2_VOICE_NOSAMPLESPLAYED);
				if (st.BuffersQueued == 0) {
					voice = v;
					break;
				}
			}
		}
		if (!voice) {
			static double s_warned = -10;
			if (Now() - s_warned > 5) { s_warned = Now(); spdlog::warn("Sounds: every voice busy, {} not played", a_voice.name); }
			return;  // all busy: one sound fewer is never heard
		}
		voice->Stop();
		voice->FlushSourceBuffers();
		voice->SetVolume(vol);
		voice->SetFrequencyRatio(std::clamp(a_voice.pitch, 0.25f, 2.0f));
		XAUDIO2_FILTER_PARAMETERS fp{ LowPassFilter, 1.0f, 1.0f };
		if (a_voice.lowpass > 0.0f) {
			fp.Frequency = (std::min)(1.0f, 2.0f * std::sin(3.14159265f * a_voice.lowpass / kRate));
			fp.OneOverQ = 1.4142f;
		}
		voice->SetFilterParameters(&fp);
		SetPan(voice, a_voice.pan);
		XAUDIO2_BUFFER buf{};
		buf.AudioBytes = static_cast<UINT32>(it->second.size() * 2);
		buf.pAudioData = reinterpret_cast<const BYTE*>(it->second.data());
		buf.Flags = XAUDIO2_END_OF_STREAM;
		voice->SubmitSourceBuffer(&buf);
		voice->Start();
	}

	void Take(const std::string& a_prefix, float a_volume, float a_pitchJitter, float a_pan)
	{
		const int n = Count(a_prefix);
		const std::string name = n > 0 ? a_prefix + std::to_string(std::rand() % n) : a_prefix;
		const float j = (static_cast<float>(std::rand()) / RAND_MAX - 0.5f) * 2.0f * a_pitchJitter;
		Play({ name, a_volume, 1.0f + j, 0.0f, a_pan });
	}

	bool LoadGame(const std::string& a_name, const char* a_path)
	{
		std::lock_guard lk(g_mtx);
		if (g_bank.contains(a_name)) {
			return true;
		}
		RE::BSResourceNiBinaryStream st(a_path);
		if (!st.good() || !st.stream) {
			spdlog::warn("Sounds: the game has no {}", a_path);
			return false;
		}
		const std::uint32_t total = st.stream->totalSize;
		std::vector<char>   b(total);
		if (total == 0 || !st.read(b.data(), total)) {
			spdlog::warn("Sounds: couldn't read {} ({} bytes)", a_path, total);
			return false;
		}
		std::vector<std::int16_t> pcm;
		if (!DecodeWav(b.data(), b.size(), pcm)) {
			spdlog::warn("Sounds: {} isn't 16-bit PCM", a_path);
			return false;
		}
		g_bank.emplace(a_name, std::move(pcm));
		return true;
	}

	void SetLoop(const std::string& a_name, float a_volume, float a_pitch)
	{
		std::lock_guard lk(g_mtx);
		if (!Init()) {
			return;
		}
		auto& l = g_loops[a_name];
		if (!l.voice) {
			auto it = g_bank.find(a_name);
			if (it == g_bank.end() || a_volume <= 0.0f) {
				return;
			}
			const auto wf = Format();
			if (FAILED(g_xa->CreateSourceVoice(&l.voice, &wf, 0, 2.0f)) || !l.voice) {
				l.voice = nullptr;
				return;
			}
			XAUDIO2_BUFFER buf{};
			buf.AudioBytes = static_cast<UINT32>(it->second.size() * 2);
			buf.pAudioData = reinterpret_cast<const BYTE*>(it->second.data());
			buf.LoopCount = XAUDIO2_LOOP_INFINITE;
			l.voice->SetVolume(0.0f);
			l.voice->SubmitSourceBuffer(&buf);
			l.voice->Start();
		}
		l.vol = a_volume <= 0.0f ? 0.0f : l.vol + (a_volume - l.vol) * 0.4f;   // (callers ease it; this only smooths a frame's step)   // 0 is off, at once (callers ease toward 0 themselves)
		l.voice->SetVolume(g_muted ? 0.0f : l.vol * kMaster * Level(a_name));
		l.voice->SetFrequencyRatio(std::clamp(a_pitch, 0.25f, 2.0f));
	}

	void StopAll()
	{
		std::lock_guard lk(g_mtx);
		if (!g_ok) {
			return;
		}
		for (auto* v : g_pool) {
			if (v) {
				v->Stop();
				v->FlushSourceBuffers();
			}
		}
		for (auto& [name, l] : g_loops) {
			l.vol = 0.0f;
			if (l.voice) {
				l.voice->SetVolume(0.0f);
			}
		}
	}

	void SetPaused(bool a_paused)
	{
		std::lock_guard lk(g_mtx);
		static bool paused = false;
		if (!g_ok || paused == a_paused) {
			return;
		}
		paused = a_paused;
		for (auto* v : g_pool) {
			if (v) {
				a_paused ? v->Stop() : v->Start();
			}
		}
		for (auto& [name, l] : g_loops) {
			if (l.voice) {
				a_paused ? l.voice->Stop() : l.voice->Start();
			}
		}
	}

	float DefaultVolume(int a_group) { return kDefault[std::clamp(a_group, 0, 3)]; }

	float GetVolume(int a_group)
	{
		std::lock_guard lk(g_mtx);
		ReadVolumes();
		return g_vol[std::clamp(a_group, 0, 3)];
	}

	void SetVolume(int a_group, float a_volume, bool a_save)
	{
		std::lock_guard lk(g_mtx);
		ReadVolumes();
		const int g = std::clamp(a_group, 0, 3);
		g_vol[g] = std::clamp(a_volume, 0.f, 1.f);
		for (auto& [name, l] : g_loops)   // a loop that's playing follows at once
			if (l.voice) l.voice->SetVolume(g_muted ? 0.0f : l.vol * kMaster * Level(name));
		if (a_save) {
			char buf[32];
			std::snprintf(buf, sizeof buf, "%.2f", g_vol[g].load());
			WritePrivateProfileStringA("Sound", (std::string("f") + kGroups[g]).c_str(), buf, kIni.c_str());
		}
	}

	void LoadGold()
	{
		// Skyrim's own coins (Sound\fx\itm\gold in the game's sound archive), read from the game, not shipped with the mod
		for (int i = 0; i < 2; ++i) {
			LoadGame("gold_up_" + std::to_string(i), std::format("Sound\\fx\\itm\\gold\\up\\itm_gold_up_0{}.wav", i + 1).c_str());
			LoadGame("gold_down_" + std::to_string(i), std::format("Sound\\fx\\itm\\gold\\down\\itm_gold_down_0{}.wav", i + 1).c_str());
		}
		LoadGame("complete_0", "Sound\\fx\\ui\\ui_skill_increase.wav");   // the skill-up chime: a book finished
	}

	void Gold(bool a_up, float a_volume)
	{
		const char* name = a_up ? "gold_up_" : "gold_down_";
		const int   n = Count(name);
		spdlog::info("Sounds: coins {} ({} takes, master {:.2f}, shop {:.2f})", name, n, g_vol[0].load(), g_vol[3].load());
		if (n > 0) Take(name, .65f * a_volume, .04f);
		else Take("coins_", .6f * a_volume, .05f);   // (the game's files not there)
	}

	void SetMuted(bool a_muted) { g_muted = a_muted; }
	bool Muted() { return g_muted; }
}
