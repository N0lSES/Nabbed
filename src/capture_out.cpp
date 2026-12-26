// The picture that's on its way to a screen, read off it. What OBS does for a screen, and why it's first here too: nothing has to be
// put together for it, so it still comes when a game leaves the graphics card no time. How it's done follows OBS's
// libobs-d3d11/d3d11-duplicator.cpp, and the pointer (which isn't in it) plugins/win-capture/cursor-capture.c (GPL-2.0-or-later,
// https://github.com/obsproject/obs-studio).
#include "capture.h"
#include <dxgi1_5.h>
#include <utility>

namespace nabbed
{
double now (); double since (int64_t);
Image arrowOf (HCURSOR c, int& hx, int& hy)
{
	ICONINFO i {}; Image p; if (!c || !GetIconInfo (c, &i)) return p; hx = (int)i.xHotspot; hy = (int)i.yHotspot; const auto read = [] (HBITMAP b, BITMAP& m) { std::vector<uint8_t> d; if (b && GetObjectW (b, sizeof m, &m) && m.bmHeight > 0) { d.resize ((size_t)m.bmHeight * (size_t)m.bmWidthBytes); GetBitmapBits (b, (LONG)d.size (), d.data ()); } return d; };
	BITMAP a {}, b {}; const auto colour = read (i.hbmColor, a), mask = read (i.hbmMask, b); const auto bit = [&] (int x, int y) { return (mask[(size_t)y * (size_t)b.bmWidthBytes + (size_t)x / 8] >> (7 - x % 8) & 1) != 0; };
	if (!colour.empty () && a.bmBitsPixel == 32)
	{
		p = Image (a.bmWidth, a.bmHeight); bool sees = false; for (int y = 0; y < p.h; y++) for (int x = 0; x < p.w; x++) { memcpy (&p.at (x, y), &colour[(size_t)y * (size_t)a.bmWidthBytes + (size_t)x * 4], 4); sees = sees || p.at (x, y) >> 24; } if (!sees && !mask.empty () && b.bmWidth >= p.w && b.bmHeight >= p.h) for (int y = 0; y < p.h; y++) for (int x = 0; x < p.w; x++) if (!bit (x, y)) p.at (x, y) |= 0xFF000000u;
	}
	else if (!mask.empty () && !i.hbmColor) { p = Image (b.bmWidth, b.bmHeight / 2); for (int y = 0; y < p.h; y++) for (int x = 0; x < p.w; x++) { const bool keep = bit (x, y), on = bit (x, y + p.h); p.at (x, y) = !keep ? (on ? 0xFFFFFFFFu : 0xFF000000u) : on ? 0xFF808080u : 0; } } // (some points turn into the opposite of what's behind them. Grey is seen on anything)
	DeleteObject (i.hbmColor); DeleteObject (i.hbmMask); return p;
}
class Read final : public Grab
{
public:
	Read (ID3D11Device* d, IDXGIOutput* o, HWND a, const RECT& r, bool pointer) : win (a), box (r), arrows (pointer) { how = L"off the screen"; d->AddRef (); dev.p = d; o->AddRef (); output.p = o; d->GetImmediateContext (ctx.put ()); }
	bool open ()
	{
		dup = {}; Com<IDXGIOutput5> five; Com<IDXGIOutput1> one; const DXGI_FORMAT f[] = {DXGI_FORMAT_B8G8R8A8_UNORM}; HRESULT hr = E_FAIL; if (SUCCEEDED (output.as (five))) hr = five->DuplicateOutput1 (dev.p, 0, 1, f, dup.put ()); if (FAILED (hr) && SUCCEEDED (output.as (one))) hr = one->DuplicateOutput (dev.p, dup.put ()); if (FAILED (hr)) { dup = {}; return false; } DXGI_OUTDUPL_DESC q {}; dup->GetDesc (&q); if (q.Rotation != DXGI_MODE_ROTATION_IDENTITY && q.Rotation != DXGI_MODE_ROTATION_UNSPECIFIED) { dup = {}; return false; } return true; // (one that stands on its side comes lying down)
	}
	bool look () override
	{
		if (win && GetForegroundWindow () != win) { over = true; return false; } // (what's in front of the game now is none of its business)
		bool fresh = false; const double t = now (); double then = t; const auto step = [&] (int k) { const double n = now (); slow[k] = std::max (slow[k], n - then); then = n; };
		if (!dup) { if (t - lostAt > 3) { over = true; return false; } if (t < tryAt) return false; tryAt = t + 0.2; if (!open ()) return false; } // (it's taken away when the screen changes, or a game takes it over, and can be had again after)
		DXGI_OUTDUPL_FRAME_INFO i {}; Com<IDXGIResource> r; const HRESULT hr = dup->AcquireNextFrame (0, &i, r.put ()); step (ASKING); const bool quick = then - t < 0.004;
		if (hr == S_OK)
		{
			lostAt = t; Com<ID3D11Texture2D> f; if ((i.LastPresentTime.QuadPart || !tex) && r && SUCCEEDED (r.as (f))) // (otherwise only the pointer moved)
			{
				D3D11_TEXTURE2D_DESC d {}; f->GetDesc (&d); if (!tex || w != (int)d.Width || h != (int)d.Height) { D3D11_TEXTURE2D_DESC q {}; q.Width = d.Width; q.Height = d.Height; q.MipLevels = q.ArraySize = 1; q.Format = DXGI_FORMAT_B8G8R8A8_UNORM; q.SampleDesc.Count = 1; q.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET; if (d.Format == q.Format && SUCCEEDED (dev->CreateTexture2D (&q, nullptr, tex.put ()))) { tex->SetEvictionPriority (DXGI_RESOURCE_PRIORITY_MAXIMUM); w = (int)d.Width; h = (int)d.Height; } else { tex = {}; over = true; } }
				if (tex) { ctx->CopyResource (tex.p, f.p); const int64_t n = std::max<UINT> (1, i.AccumulatedFrames); came += n; if (n > 1 && quick && t - askedAt < 0.004) together += n - 1; fresh = true; at_ = i.LastPresentTime.QuadPart ? since (i.LastPresentTime.QuadPart) : t; if (freshAt > 0 && t - freshAt > gap) { gap = t - freshAt; meanwhile = n; } freshAt = t; }
			}
			step (TAKING); f = {}; r = {}; dup->ReleaseFrame (); step (LETTING);
		}
		else if (hr == DXGI_ERROR_WAIT_TIMEOUT) lostAt = t; else { dup = {}; tryAt = t; }
		const bool moved = arrow (); step (POINTER); askedAt = now (); asking = std::max (asking, askedAt - t); owed = moved || owed; if (fresh) { at = std::max (at, at_); owed = false; return true; }
		const double when = owed ? turnAfter (at, t, hz) : 0; if (!when) return false; at = when; owed = false; return true; // (a mouse says it moved up to 8000 times a second. The screen shows that no oftener than anything else, and with the next picture if there is one)
	}
private:
	bool arrow () // true: it changed
	{
		CURSORINFO c {}; c.cbSize = sizeof c; const bool on = arrows && tex && GetCursorInfo (&c) && (c.flags & CURSOR_SHOWING) && PtInRect (&box, c.ptScreenPos); if (!on) return std::exchange (pointed, false);
		if (c.hCursor != which) { which = c.hCursor; hx = hy = 0; shape = arrowOf (c.hCursor, hx, hy); shapes++; } const int x = c.ptScreenPos.x - box.left - hx, y = c.ptScreenPos.y - box.top - hy; const bool same = pointed && x == px && y == py && shapes == drawn; pointed = (bool)shape; px = x; py = y; drawn = shapes; return !same && pointed;
	}
	HWND win; RECT box; double at_ = 0; bool arrows; Com<ID3D11Device> dev; Com<ID3D11DeviceContext> ctx; Com<IDXGIOutput> output; Com<IDXGIOutputDuplication> dup; double lostAt = now (), tryAt = 0, freshAt = 0; HCURSOR which = nullptr; bool owed = false; double askedAt = 0; int hx = 0, hy = 0, drawn = 0;
};
std::unique_ptr<Grab> outGrab (ID3D11Device* d, HMONITOR m, HWND game, bool pointer)
{
	Com<IDXGIDevice> g; Com<IDXGIAdapter> a; if (!m || FAILED (d->QueryInterface (__uuidof (IDXGIDevice), g.out ())) || FAILED (g->GetAdapter (a.put ()))) return nullptr; Com<IDXGIOutput> o;
	for (UINT i = 0; SUCCEEDED (a->EnumOutputs (i, o.put ())); i++) { DXGI_OUTPUT_DESC q {}; if (FAILED (o->GetDesc (&q)) || q.Monitor != m) continue; auto r = std::make_unique<Read> (d, o.p, game, q.DesktopCoordinates, pointer); for (int k = 0; k < 4; k++) { if (r->open ()) return r; Sleep (100); } return nullptr; } return nullptr; // (only one may read it at a time: the one before may still be letting go. And a screen on another card can't be read from this one)
}
} // namespace nabbed
