// Hearthquill - write, bind, print and sell books. Audio adapted from Hearthenchant (same author).
// Copyright (C) 2026 evodube. GPL-3.0 (LICENSE.txt).
#pragma once

// The lab's sounds, played through our own XAudio2 voices (the game's sound system is paused with the game).
// The WAVs (48 kHz 16-bit mono) are in Data\SKSE\Plugins\Hearthquill\Sounds (art/sounds.py makes them).
namespace Audio
{
	struct Voice
	{
		std::string name;            // a sound in the bank: chop_3, log_1, splash_0 ...
		float       volume = 1.0f;
		float       pitch = 1.0f;    // frequency ratio
		float       lowpass = 0.0f;  // cutoff in Hz; 0 = none
		float       pan = 0.0f;      // -1 left .. 1 right
	};

	bool   Ready();
	void   Play(const Voice& a_voice);
	void   Take(const std::string& a_prefix, float a_volume, float a_pitchJitter = 0.06f, float a_pan = 0.0f);  // a random take
	int    Count(const std::string& a_prefix);  // how many takes a sound has (chop_ -> 6)
	void   SetLoop(const std::string& a_name, float a_volume, float a_pitch = 1.0f);  // loop_glue, loop_roller: eased toward the volume; 0 silences it at once
	// one of the game's own sounds, read from its archives into the bank under a_name (16-bit PCM .wav), once
	bool   LoadGame(const std::string& a_name, const char* a_path);
	void   StopAll();
	// the Sound tab's sliders: 0 Master, 1 Press (creaks, platen, carriage, paper, roller), 2 Binding (awl, needle, shears,
	// paste, leather), 3 Menu (coins, pages); 0..1 (to start: 50%, 70%, 80%, 80%); saved to Hearthquill.ini [Sound] when a_save
	float  DefaultVolume(int a_group);
	float  GetVolume(int a_group);
	void   SetVolume(int a_group, float a_volume, bool a_save);
	void   LoadGold();   // the game's coin sounds read from its archive into the bank (at data loaded, on the main thread)
	void   Gold(bool a_up, float a_volume = 1.0f);   // Skyrim's gold up (selling) / gold down (buying), at the Shop slider
	void   SetMuted(bool a_muted);
	void   SetPaused(bool a_paused);  // everything playing held where it is (the lab paused), and let go on
	bool   Muted();
	double Now();  // seconds, for spacing sounds out
}
