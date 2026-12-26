// Scenes: what's in the picture, and where. The stage puts them together, many times a second.
#pragma once
#include <array>
#include "capture.h"
#include "ui.h"
#include <d2d1_1.h>
#include <map>
#include <utility>

namespace nabbed
{
struct Source
{
	std::string id, kind, target, name; // kind: game, window, screen, camera, picture, words, music. target: which one, or the words
	double x = 0, y = 0, w = 1, h = 1; bool shown = true; // parts of the whole picture
	bool locked = false; double left = 0, top = 0, right = 0, bottom = 0; // locked: it can't be moved by accident. The rest: how much of each side is cut off
	bool operator== (const Source&) const = default;
};
struct Scene { std::string name; std::vector<Source> has; bool operator== (const Scene&) const = default; }; // the first is in front
struct Area { double x = 0, y = 0, w = 0, h = 0; bool in (double a, double b) const { return a >= x && b >= y && a < x + w && b < y + h; } };
Area fitInside (const Area& box, double shape, double canvas); // shape, canvas: how wide for how high

class Stage // everything here happens on one thread
{
public:
	bool start (int w, int h); // false: no graphics at all
	bool size (int w, int h);
	void set (const Scene& s, bool fade); // fade: from what's there now
	void draw (const Game&, bool pointer); // onto the picture
	ID3D11Texture2D* picture () const { return plain ? plain.p : tex.p; }
	bool news () const { return fresh_ || !plain; } // not the same picture as last time
	int rate (const Game&); // how many a second the screen does that's being recorded
	int hz (); // the same, for what follows says
	std::array<double, Grab::STEPS> slow (); // the longest each part of looking took, since it was last asked
	bool follows (); // it's one thing in the whole picture, that says when each picture of it was shown
	bool peek (); // has it shown another one? For follows. draw is what takes it
	double shownAt () const { return shown_; } int64_t shownYet () const { return came_; } // after draw or peek: when it was, and how many there have been
	void compose (); // whole, if what's in picture was only one thing and wasn't drawn onto it
	Image copy (int w); // as it is now. w: how wide
	std::map<std::string, Area> places; // where each one was drawn
	bool lost () const { return !dev || FAILED (dev->GetDeviceRemovedReason ()); }
	bool empty = true; // nothing to see
	void know (std::vector<Screen> s) { mons = std::move (s); monsAt = 1e18; } // the screens, so it needn't ask
	struct Seen { int64_t came = 0, fresh = 0; double still = 0; int64_t meanwhile = 0; const wchar_t* how = L""; int64_t together = 0; double asking = 0; }; Seen seen () { Seen s = seen_; for (auto& [id, l] : live) if (l.grab) s.came += l.grab->came - l.counted, l.counted = l.grab->came, s.how = l.grab->how, s.together += l.grab->together.exchange (0), s.asking = std::max (s.asking, std::exchange (l.grab->asking, 0.0)), s.meanwhile = std::exchange (l.grab->meanwhile, 0), l.grab->gap = 0; seen_ = {}; return s; } // since it was last asked: how many pictures came, how many times there was a new one to draw, and the longest wait for one
	void rest (); // lets go of the windows and cameras
	int w = 0, h = 0; bool warp = false; std::wstring turn; // turn: whether Windows lets it go before a game
	 Com<ID3D11Device> dev; Com<ID3D11DeviceContext> ctx; Com<ID2D1DeviceContext> d2;
	Com<ID2D1Bitmap1> whole; // the picture, for the preview to draw
private:
	Com<ID3D11Texture2D> plain; struct Live; struct Making { std::atomic<bool> done {false}; std::unique_ptr<Grab> grab; HWND of = nullptr; bool full = false; }; void ask (Live&, HWND, HMONITOR, bool pointer); // (somewhere else: Windows can take half a second over it)
	struct Live { std::shared_ptr<Making> making; Com<ID2D1Bitmap1> arrow; int shapes = 0; bool noOut = false, saw = false, peeked = false; int64_t counted = 0; std::string kind, target; std::unique_ptr<Grab> grab; HWND of = nullptr; HMONITOR mon = nullptr; std::unique_ptr<Camera> cam; Image still; Com<ID2D1Bitmap1> bmp; ID3D11Texture2D* from = nullptr; double shape = 0, tryAt = 0, gotAt = 0; bool used = false; Playing song; };
	void see (Live&, const Source&, const Game&, bool pointer, double now); Com<ID2D1Bitmap1> wrap (ID3D11Texture2D*, bool target = false); Com<ID2D1Bitmap1> made (const Image&);
	Live* only (); double shown_ = 0; int64_t came_ = 0; Seen seen_; bool fresh_ = false; double freshAt = 0; std::vector<Screen> mons; double monsAt = -9; Scene scene; Com<ID3D11Texture2D> beforeTex; Com<ID2D1Bitmap1> before; double fadeFrom = -9; std::map<std::string, Live> live; Com<ID3D11Texture2D> tex;
};
double since (int64_t counter); // the same clock, for something Windows gave the time of (QueryPerformanceCounter)
double now (); // seconds, for as long as the program runs
HWND findWindow (const std::string& target); // "its program|its title": the title may have changed since
} // namespace nabbed
