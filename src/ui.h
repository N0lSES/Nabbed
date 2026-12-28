// Drawing for the parts that have to be there at once: the capture screen, the preview, pins and the menu.
#pragma once
#include "base.h"
#include "image.h"
#include "titles.h"
#include <d2d1.h>
#include <dwrite.h>
#include <dwrite_3.h>
#include <wincodec.h>
#include <map>

namespace nabbed
{
namespace colour { enum : uint32_t { bg = 0x292929, panel = 0x141414, line = 0x3C3C3A, strong = 0x4A4A48, text = 0xEBEBE6, muted = 0xBFBFBA, hover = 0x3A3A38, light = 0xE1E1DC, ink = 0x141414, red = 0xFF2A1F, white = 0xFFFFFF }; } // (red is only for drawing with)

struct Ui // one of each, made the first time it's asked for
{
	static Ui& get ();
	Com<ID2D1Factory> d2d; Com<IDWriteFactory> dw; Com<IWICImagingFactory> wic; Com<IDWriteFontCollection> fonts;
	IDWriteTextFormat* format (int display, float size, bool bold);
	ID2D1PathGeometry* path (const wchar_t* d); // an SVG path, for the icons
private:
	Ui ();
	std::map<std::tuple<int, int, bool>, Com<IDWriteTextFormat>> formats;
	std::map<std::wstring, Com<ID2D1PathGeometry>> paths;
};

inline D2D1_RECT_F rect (float x, float y, float w, float h) { return {x, y, x + w, y + h}; }
inline D2D1_RECT_F rect (const Box& b) { return rect ((float)b.x, (float)b.y, (float)b.w, (float)b.h); }
inline bool in (const D2D1_RECT_F& r, float x, float y) { return x >= r.left && y >= r.top && x < r.right && y < r.bottom; }
inline D2D1_RECT_F solid (D2D1_RECT_F r, float s) { r.right -= std::min (28 * s, (r.right - r.left) / 3) * 0.75f; return r; } // where words go on the main button
enum class Side { left, middle, right };

class Canvas // drawing onto a window or a picture, measured in pixels
{
public:
	explicit Canvas (ID2D1RenderTarget* t) : rt (t) {}
	ID2D1RenderTarget* rt;
	Com<ID2D1SolidColorBrush> brush (uint32_t rgb, float a = 1) const;
	void fill (D2D1_RECT_F, uint32_t rgb, float a = 1) const;
	void frame (D2D1_RECT_F, uint32_t rgb, float w = 1, float a = 1) const; // inside its edge
	void text (const std::wstring&, D2D1_RECT_F, float size, uint32_t rgb = colour::text, bool bold = false, Side = Side::left, int display = 0) const;
	float width (const std::wstring&, float size, bool bold = false, int display = 0) const;
	void blend (D2D1_RECT_F, const std::vector<std::pair<uint32_t, float>>& to, bool down) const; // colours and how solid each is, evenly spread
	void block (D2D1_RECT_F, float s, bool hot) const; // the main button: light, a soft edge, and its right side breaking up
	template <size_t N> void title (const char* const (&rows)[N], float x, float middle, float s) const { const float p = std::max (1.f, std::round (2 * s)); x = std::round (x); const float y = std::round (middle - (float)N * p / 2); const auto b = brush (colour::text); if (b) for (size_t j = 0; j < N; j++) for (size_t i = 0; rows[j][i]; i++) if (rows[j][i] == '#') { const D2D1_RECT_F q {x + (float)i * p, y + (float)j * p, x + (float)(i + 1) * p, y + (float)(j + 1) * p}; rt->FillRectangle (&q, b.p); } }
	void picked (D2D1_RECT_F, float s) const; // the stroke under something that's picked
	void icon (const wchar_t* d, D2D1_RECT_F, float size, uint32_t rgb) const;
	Com<ID2D1Bitmap> bitmap (const Image&) const;
	Com<ID2D1Bitmap> bitmap (const Image&, Box part) const;
};
Image picture (int w, int h, const std::function<void (Canvas&)>&, const Image* under = nullptr); // drawn without a window

class Surface // a borderless window that draws itself and knows what's under the mouse
{
public:
	virtual ~Surface ();
	HWND hwnd = nullptr;
	float s = 1; // Windows' scaling where it is
	void redraw () const { if (hwnd) InvalidateRect (hwnd, nullptr, FALSE); }
	void drawNow ();
	void close (); // and it's gone soon after
	void drawOn (Canvas& c) { hits.clear (); paint (c); }
protected:
	struct Hit { D2D1_RECT_F r; std::function<void ()> go; std::wstring tip; bool drag = false; }; // drag: down (), moved () and up () see to it
	std::vector<Hit> hits; float mx = -1, my = -1; bool pressed = false;
	bool create (const wchar_t* title, Box screen, DWORD ex, bool taskbar = false);
	void hit (D2D1_RECT_F r, std::function<void ()> go, std::wstring tip = {}) { hits.push_back ({r, std::move (go), std::move (tip)}); }
	bool over (const D2D1_RECT_F& r) const { return in (r, mx, my); }
	const Hit* under () const { for (auto i = hits.rbegin (); i != hits.rend (); ++i) if (in (i->r, mx, my)) return &*i; return nullptr; }
	virtual void paint (Canvas&) = 0;
	virtual void newTarget () {} // pictures kept for the old one are no use now
	virtual void moved () {}
	virtual void down () {}
	virtual void up () {}
	virtual void left () {}
	virtual bool message (UINT, WPARAM, LPARAM, LRESULT&) { return false; }
	virtual void closed () {}
	ID2D1RenderTarget* target () const { return rt.p; }
private:
	Com<ID2D1HwndRenderTarget> rt;
	const std::function<void ()>* held = nullptr; int heldAt = -1; bool leaving = false;
	static LRESULT CALLBACK proc (HWND, UINT, WPARAM, LPARAM);
};
} // namespace nabbed
