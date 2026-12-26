// Where pictures come from: a window, a screen or a camera, and which window is a game. Games are never touched: Windows
// is asked what their window looks like, and nothing more.
#pragma once
#include "base.h"
#include "image.h"
#include <memory>
#include <cmath>
#include <d3d11.h>
#include <atomic>
#include <mutex>
#include <thread>

namespace nabbed
{
class Grab // something on the screen, as it changes
{
public:
	virtual ~Grab () = default;
	virtual bool look () = 0; // true: there's a new picture
	Com<ID3D11Texture2D> tex; int w = 0, h = 0; bool over = false; // over: it's gone
	const wchar_t* how = L"asked of Windows"; bool pointed = false; Image shape; int shapes = 0, px = 0, py = 0; // pointed: the pointer isn't in the picture, and goes on top. shapes: goes up with every new shape. px, py: where its corner goes
	int hz = 0; // how many a second the screen it's on does. 0: not known
	double at = 0; // when this one was shown, by the program's clock
	int64_t meanwhile = 0; double gap = 0; // the longest wait for a new one, and how many the screen showed during it: many, and it was only us that waited
	enum { ASKING, TAKING, LETTING, POINTER, STEPS }; double slow[STEPS] {}; // the longest each part of looking took, until whoever's curious puts them back
	std::atomic<int64_t> together {0}; double asking = 0; // asking: the longest it took to answer. together: how many were lost before they could be had: Windows handed over several as one, right after it was last asked
	std::atomic<int64_t> came {0}; // how many pictures Windows has sent, wanted or not
	static inline std::unique_ptr<Grab> (*instead) (ID3D11Device*) = nullptr; // for the tests: in place of a screen
	static inline std::atomic<int64_t> every {83333}; // it needn't send them closer together than this, in ten-millionths of a second
};
inline double turnAfter (double at, double t, int hz) { const double turn = 1.0 / (hz > 0 ? hz : 60); return t - at < turn * 1.6 ? 0 : at + std::floor ((t - at) / turn) * turn; } // when a screen that last showed something new at at has shown a pointer that moved. 0: it hasn't yet, or there's a new picture about to come that has it
std::unique_ptr<Grab> outGrab (ID3D11Device*, HMONITOR, HWND game, bool pointer); // off the screen itself (capture_out.cpp). Null where it can't be. game: only for as long as that's in front
bool fillsScreen (HWND); Image arrowOf (HCURSOR, int& hotX, int& hotY); // what a pointer looks like
std::unique_ptr<Grab> copyGrab (ID3D11Device*, HWND, HMONITOR); // the slow way, that always works. To be used where it was made
// Windows' own way of doing it (capture_win.cpp). Null where it can't. It can take a while, so it's asked for from another thread
std::unique_ptr<Grab> winGrab (ID3D11Device*, HWND, HMONITOR, bool pointer);

struct Screen { std::wstring device, name; Box box; HMONITOR h = nullptr; bool main = false; int hz = 60; };
int hzOf (HMONITOR); // how many pictures a second it does
std::vector<Screen> screens ();
struct Window { HWND h = nullptr; DWORD pid = 0; std::wstring title, path, name; }; // path: its program. name: what to call it
std::vector<Window> windows (); // front to back, without Windows' own
Window windowOf (HWND);

struct Game { HWND h = nullptr; DWORD pid = 0; std::wstring path, name; explicit operator bool () const { return h != nullptr; } bool operator== (const Game&) const = default; };
bool looksLikeGame (const std::wstring& path); // by where it's installed
std::wstring gameName (const std::wstring& path, const std::wstring& title, const std::wstring& described);
Game findGame (const Game& now, const std::vector<std::wstring>& also); // also: programs that count as games. The one being watched stays until it's closed or another is in front

class Camera
{
public:
	struct Which { std::wstring id, name; }; static std::vector<Which> all ();
	explicit Camera (std::wstring id); ~Camera ();
	bool look (Image&); // true: a new picture
	bool over () const { return gone; }
private:
	std::wstring id; std::mutex lock; Image now; bool fresh = false; std::atomic<bool> quit {false}, gone {false}; std::thread thread;
};

struct Playing { std::wstring title, artist; bool on = false; bool operator== (const Playing&) const = default; };
Playing playing (); // what Nabbit or any other player says is on. It may take a moment
} // namespace nabbed
