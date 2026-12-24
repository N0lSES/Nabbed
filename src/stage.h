// Scenes: what's in the picture, and where. The stage puts them together, many times a second.
#pragma once
#include "capture.h"
#include "ui.h"
#include <d2d1_1.h>
#include <map>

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
	ID3D11Texture2D* picture () const { return tex.p; }
	Image copy (int w); // as it is now. w: how wide
	std::map<std::string, Area> places; // where each one was drawn
	bool lost () const { return !dev || FAILED (dev->GetDeviceRemovedReason ()); }
	bool empty = true; // nothing to see
	void rest (); // lets go of the windows and cameras
	int w = 0, h = 0; bool warp = false; std::wstring turn; // turn: whether Windows lets it go before a game
	 Com<ID3D11Device> dev; Com<ID3D11DeviceContext> ctx; Com<ID2D1DeviceContext> d2;
	Com<ID2D1Bitmap1> whole; // the picture, for the preview to draw
private:
	struct Live { std::string kind, target; std::unique_ptr<Grab> grab; HWND of = nullptr; HMONITOR mon = nullptr; std::unique_ptr<Camera> cam; Image still; Com<ID2D1Bitmap1> bmp; ID3D11Texture2D* from = nullptr; double shape = 0, tryAt = 0, gotAt = 0; bool used = false; Playing song; };
	void see (Live&, const Source&, const Game&, bool pointer, double now); Com<ID2D1Bitmap1> wrap (ID3D11Texture2D*, bool target = false); Com<ID2D1Bitmap1> made (const Image&);
	std::vector<Screen> mons; double monsAt = -9; Scene scene; Com<ID3D11Texture2D> beforeTex; Com<ID2D1Bitmap1> before; double fadeFrom = -9; std::map<std::string, Live> live; Com<ID3D11Texture2D> tex;
};
double now (); // seconds, for as long as the program runs
HWND findWindow (const std::string& target); // "its program|its title": the title may have changed since
} // namespace nabbed
