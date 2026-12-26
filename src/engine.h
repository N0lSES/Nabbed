// The part that never stops: draws the picture, listens, holds on to the last while, and writes recordings.
//
// Holding on works like OBS's replay buffer (plugins/obs-ffmpeg/obs-ffmpeg-mux.c, GPL-2.0-or-later): what's kept is the
// packed video, thrown away from the front a whole run of pictures at a time, so saving is only writing down what's there.
#pragma once
#include "encode.h"
#include "sound.h"
#include "preview.h"
#include "stage.h"
#include "strain.h"
#include <atomic>
#include <condition_variable>
#include <dxgi1_2.h>
#include <utility>

namespace nabbed
{
class Held // the last while
{
public:
	void add (const Packet&); void clear () { all.clear (); keys.clear (); bytes = 0; } double keep = 30; // seconds
	double seconds () const; size_t size () const { return bytes; }
	std::vector<Packet> last (double seconds, int64_t to) const; // to: 90000 a second. Starts at a picture that can start a video
private:
	std::deque<Packet> all; std::deque<int64_t> keys; size_t bytes = 0; int64_t end = 0;
};
class Writer // one file, written somewhere else so nothing waits for the disk
{
public:
	struct End { fs::path to; bool ok = false; double length = 0; };
	Writer (fs::path to, Shape, int64_t from, std::function<void (End)> done, const std::vector<Packet>& first = {}); ~Writer (); // from: when it starts, 90000 a second. first: what there is already
	void add (Packet); void close (); // close: that's all of it
	bool failed () const { return bad; } const int64_t from; const fs::path to;
private:
	bool fit (Packet&) const; Shape shape; std::function<void (End)> done; std::mutex lock; std::condition_variable wake; std::deque<Packet> todo; bool last = false; std::atomic<bool> bad {false}; std::thread thread;
};

struct Kept { fs::path file; bool ok = false, whole = false; double length = 0; std::vector<double> marks; Image look; std::wstring game; std::vector<std::string> sounds; int w = 0, h = 0; std::wstring problem; }; // whole: a recording, not the last while
struct Config
{
	int h = 1080, fps = 60; /* 0: as many as the screen does */ double quality = 1; bool hold = true, onlyGames = true, pointer = true, whole = false; double seconds = 30; // h: 0 for as big as the screen. whole: records games from start to end by itself
	bool track[CHANNELS] {true, true, true, true}; std::vector<std::wstring> games; bool operator== (const Config&) const = default;
};
// A screen shows its pictures at an even pace, but Windows says when each one was shown give or take a millisecond or so. This finds the pace, and gives the
// times as they really were. A screen without a pace of its own (G-Sync, FreeSync) shows them whenever they come, and then what Windows says is left alone.
struct Steady
{
	double at = 0, step = 0, off = 0.25; int hz = 0; bool even = false; // off: how far from the pace they are, as a part of it. A quarter is what no pace at all gives
	double next (double shown, int rate);
};
int bitsFor (int w, int h, int fps, double quality);
struct Status { bool on = false, card = false, recording = false, paused = false, empty = true; int fps = 0, w = 0, h = 0; int64_t missed = 0, all = 0; double held = 0, recorded = 0, memory = 0; std::wstring encoder, game, problem; };

class Engine
{
public:
	struct Out { std::function<void (Kept)> kept; std::function<fs::path (const std::wstring& game)> place; std::function<void (std::wstring)> trouble; std::function<void ()> game; std::function<void (const std::wstring&)> log; }; // called from other threads. place: where a recording that starts by itself goes
	explicit Engine (Out); ~Engine ();
	void set (const Config&); void scene (const Scene&, bool fade = false); void view (HWND); void select (std::string id); // view: where to show it, or nowhere
	bool save (double seconds, const fs::path&, double when = 0); // when: up to then, by now (). 0 for this moment. False: nothing's held
	bool record (const fs::path&); void stop (); bool recording () const { return rolling; } void pause (bool); // what happens while it's paused isn't in the recording
	void mark (); Image shot (int w = 0); Status status (); Game game (); std::map<std::string, Area> places ();
	Listener& sound () { return *ears; }
	static inline std::atomic<bool> again {false}; // for the tests: the encoder stops, and another's started
private:
	struct Ask { double at, seconds; fs::path to; Image look; std::wstring game; }; struct Roll { std::unique_ptr<Writer> file; fs::path to; double asked = 0, end = 0; struct Gap { int64_t a, b; }; std::shared_ptr<std::vector<Gap>> gaps = std::make_shared<std::vector<Gap>> (); bool back = false; std::shared_ptr<Image> look = std::make_shared<Image> (); std::wstring game; };
	void run (); void watch (); void turn (); void heard (int64_t, const float* const[], const float*); void packed (const Packet&); void settle (double heardTo); void show (); std::wstring about () const; bool begin (); void end (bool keepRoll); Shape shapeNow () const; std::vector<double> marksIn (double a, double b) const; static constexpr int64_t OPEN = INT64_MAX;
	void line (bool seen, bool playing); Strain strain; Bytes sps, pps; int64_t cameAt = 0, paceFrom = 0, lostNow = 0; double pace = 0, paceAt = 0, preview = 0, cameWhen = 0, shownThen = 0; Steady steady;
	struct Hitch { double at, gap; int lost; const wchar_t* why; double took; }; std::vector<Hitch> hitches; std::vector<float> gaps; int hitched = 0; double usual = 0, overslept = 0, worked = 0, wasThen = 0; // stutters since the last line in the log: when in the recording, how long, and what took longest meanwhile // following what's shown: how much of it has been seen to, and how fast it goes
	int64_t sent = 0, keyAt = 0, spared = 0; int packs = 0; // sps, pps: what's held was packed with. spared: pictures that were the same as the one before, not sent as the card had enough to do
	Out out; std::mutex voice, lock; std::thread thread, watching; Game found; std::vector<Screen> foundScreens; bool looked = false; std::atomic<bool> covered {false}; // voice: held while sound's being packed, and always taken before lock
	 std::atomic<bool> quit {false}, rolling {false}; Config want, have; Scene scene_; bool newScene = false, fade_ = false; HWND at = nullptr; std::string chosen; Status st; Game now_; std::vector<double> marks; std::map<std::string, Area> where;
	Stage stage; std::unique_ptr<Pack> pack; int skip = 0; Held held; std::vector<Ask> asks; std::unique_ptr<Roll> roll; std::vector<std::unique_ptr<Writer>> writing;
	std::vector<std::unique_ptr<Voice>> voices; std::vector<int> from; std::vector<int64_t> said; std::vector<std::string> names; bool speak = false; int64_t block = -1; // from: which channel each track is, -1 for everything
	std::unique_ptr<Preview> look; double lookAt = 0, nextAt = 0; std::unique_ptr<Listener> ears; int64_t last = -1; int broke = 0, packedFrames = 0; int64_t missedBefore = 0, lateBefore = 0, late = 0; double seenTo = 0, most = 0; double shownWhen = 0, logAt = 0, slowest = 0; std::vector<Screen> mons; double startedAt = 0, fpsAt = 0; int frames = 0; struct Copy { int w; Image* to; HANDLE done; }; std::vector<Copy> copies; HANDLE timer = nullptr;
};
} // namespace nabbed
