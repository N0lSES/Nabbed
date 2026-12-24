// What's heard: the game, the voice chat, the music and the microphone, each apart from the others.
//
// Listening to one program at a time is done the way OBS does it (win-wasapi, GPL-2.0-or-later): Windows is asked for the
// sound of a process and what it started.
#pragma once
#include "base.h"
#include <atomic>
#include <mutex>
#include <thread>

namespace nabbed
{
enum Channel { GAME, CHAT, MIC, MUSIC, CHANNELS };
inline const char* const CHANNEL[] = {"Game", "Voice chat", "Mic", "Music"};
Channel channelOf (std::wstring exe); // which one a program's sound belongs to, by its name

class Pool // sound arriving from several places, put together at the right moment
{
public:
	Pool () : ring ((size_t)SIZE * 2) {}
	void add (int64_t at, const int16_t*, size_t frames); // at: 48000 a second since the start
	void take (int64_t at, float* out, size_t frames); // and it's gone from here
private:
	static constexpr int64_t SIZE = 48000 * 4; std::vector<float> ring; int64_t taken = 0; std::mutex lock;
};

class Listener
{
public:
	using Out = std::function<void (int64_t at, const float* const each[CHANNELS], const float* mixed)>; // 1024 moments, two channels, loudness and mutes done
	static constexpr size_t BLOCK = 1024;
	Listener (std::function<double ()> clock, Out); ~Listener (); // clock: seconds
	std::atomic<float> loud[CHANNELS] {1, 1, 1, 1}; std::atomic<bool> mute[CHANNELS] {}; std::atomic<bool> leave[CHANNELS] {}; // leave: out of the mix
	float level (int c) { return top[c].exchange (0); } // the loudest it's been since last asked
	void game (DWORD pid) { gamePid = pid; } // 0: none, and every other program counts instead
	void mic (std::wstring id); // empty: the one Windows uses
	void on (bool o) { listening = o; } // off: nothing is listened to at all
	bool apart () const { return each; } // false: this Windows can only give everything at once
	struct Mic { std::wstring id, name; }; static std::vector<Mic> mics ();
private:
	struct Ear; void run (); void look (); std::function<double ()> clock; Out out; Pool pool[CHANNELS]; std::atomic<float> top[CHANNELS] {}; std::atomic<DWORD> gamePid {0}; std::atomic<bool> listening {false}, quit {false}, each {true}; std::mutex lock; std::wstring micId; std::vector<std::unique_ptr<Ear>> ears; std::thread thread;
};
} // namespace nabbed
