#include "stage.h"
#include "image.h"
#include <atomic>
#include <d3d10.h>

namespace nabbed
{
static double perSecond () { static const double f = [] { LARGE_INTEGER n; QueryPerformanceFrequency (&n); return (double)n.QuadPart; } (); return f; }
static int64_t begun () { static const int64_t from = [] { LARGE_INTEGER n; QueryPerformanceCounter (&n); return n.QuadPart; } (); return from; }
double since (int64_t c) { return (double)(c - begun ()) / perSecond (); }
double now () { const int64_t from = begun (); LARGE_INTEGER n; QueryPerformanceCounter (&n); return (double)(n.QuadPart - from) / perSecond (); }
Area fitInside (const Area& b, double shape, double canvas)
{
	if (shape <= 0 || b.w <= 0 || b.h <= 0) return b; const double is = b.w / b.h * canvas; Area r = b; if (shape > is) { r.h = b.w * canvas / shape; r.y += (b.h - r.h) / 2; } else { r.w = b.h * shape / canvas; r.x += (b.w - r.w) / 2; } return r;
}
HWND findWindow (const std::string& t)
{
	const auto bar = t.find ('|'); const std::wstring path = wide (t.substr (0, bar)), title = bar == std::string::npos ? L"" : wide (t.substr (bar + 1)); HWND near_ = nullptr; for (const auto& w : windows ()) if (_wcsicmp (w.path.c_str (), path.c_str ()) == 0) { if (w.title == title) return w.h; if (!near_) near_ = w.h; } return near_;
}

void hurry (const wchar_t* as) { using F = HANDLE (WINAPI*) (LPCWSTR, LPDWORD); static const auto f = (F)(void*)GetProcAddress (LoadLibraryExW (L"avrt.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32), "AvSetMmThreadCharacteristicsW"); DWORD n = 0; if (f) f (as, &n); }
// Whether the card sorts out for itself whose turn it is (Windows' "hardware-accelerated GPU scheduling")
static bool cardDecides (ID3D11Device* dev)
{
	struct Open { LUID id; UINT h; }; struct Ask { UINT h; int what; void* to; UINT size; }; using O = LONG (APIENTRY*) (Open*); using Q = LONG (APIENTRY*) (Ask*); using C = LONG (APIENTRY*) (const UINT*);
	const HMODULE g = GetModuleHandleW (L"gdi32.dll"); static const auto open = (O)(void*)GetProcAddress (g, "D3DKMTOpenAdapterFromLuid"); static const auto ask = (Q)(void*)GetProcAddress (g, "D3DKMTQueryAdapterInfo"); static const auto shut = (C)(void*)GetProcAddress (g, "D3DKMTCloseAdapter");
	Com<IDXGIDevice> x; Com<IDXGIAdapter> a; DXGI_ADAPTER_DESC d {}; if (!open || !ask || !shut || FAILED (dev->QueryInterface (__uuidof (IDXGIDevice), x.out ())) || FAILED (x->GetAdapter (a.put ())) || FAILED (a->GetDesc (&d))) return false; Open o {d.AdapterLuid, 0}; if (open (&o)) return false; UINT caps = 0; Ask q {o.h, 70 /* what it can do since Windows 10 2004 */, &caps, sizeof caps}; const bool is = !ask (&q) && (caps & 2); shut (&o.h); return is;
}
// Asking for the first turn takes a right only administrators have, and it's off until it's switched on (as OBS does in obs-main.cpp)
static bool mayGoFirst ()
{
	HANDLE t = nullptr; if (!OpenProcessToken (GetCurrentProcess (), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &t)) return false; TOKEN_PRIVILEGES p {}; p.PrivilegeCount = 1; p.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED; const bool ok = LookupPrivilegeValueW (nullptr, L"SeIncreaseBasePriorityPrivilege", &p.Privileges[0].Luid) && AdjustTokenPrivileges (t, FALSE, &p, 0, nullptr, nullptr) && GetLastError () == ERROR_SUCCESS; CloseHandle (t); return ok;
}
bool Stage::start (int a, int b)
{
	for (const auto t : {D3D_DRIVER_TYPE_HARDWARE, D3D_DRIVER_TYPE_WARP}) for (const UINT f : {(UINT)D3D11_CREATE_DEVICE_VIDEO_SUPPORT, 0u}) if (!dev && SUCCEEDED (D3D11CreateDevice (nullptr, t, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT | f, nullptr, 0, D3D11_SDK_VERSION, dev.put (), nullptr, ctx.put ()))) warp = t == D3D_DRIVER_TYPE_WARP;
	if (!dev) return false; Com<ID3D10Multithread> m; if (SUCCEEDED (dev.as (m))) m->SetMultithreadProtected (TRUE);
	Com<IDXGIDevice> g; Com<ID2D1Factory1> f; Com<ID2D1Device> d; if (FAILED (dev.as (g)) || FAILED (Ui::get ().d2d.as (f)) || FAILED (f->CreateDevice (g.p, d.put ())) || FAILED (d->CreateDeviceContext (D2D1_DEVICE_CONTEXT_OPTIONS_NONE, d2.put ()))) return false;
	{ using F = LONG (APIENTRY*) (HANDLE, int); static const auto f = (F)(void*)GetProcAddress (GetModuleHandleW (L"gdi32.dll"), "D3DKMTSetProcessSchedulingPriorityClass"); const bool own = cardDecides (dev.p), may = mayGoFirst (); const LONG r = f && !own && !warp ? f (GetCurrentProcess (), 5) : -1, a = !r ? 0 : f ? f (GetCurrentProcess (), 4) : -1, b = a && f ? f (GetCurrentProcess (), 3) : 0; wchar_t t[120]; swprintf (t, 120, L"card's turn: %ls%ls", own ? L"its own to decide, " : L"", !r ? L"first" : !a ? L"high" : !b ? L"above the rest" : L"like the rest"); if (may) wcscat (t, L" (administrator)"); turn = t; Com<IDXGIDevice1> late; if (SUCCEEDED (dev.as (late))) late->SetMaximumFrameLatency (16); } // (first, high where that's not allowed or the card decides, or a bit above the rest: as OBS does)
	if (FAILED (g->SetGPUThreadPriority (7))) turn += L", no more than that"; // (what OBS does too: a game that uses all of the card would leave nothing for this otherwise)
	d2->SetTextAntialiasMode (D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE); return size (a, b);
}
Com<ID2D1Bitmap1> Stage::wrap (ID3D11Texture2D* t, bool target)
{
	Com<ID2D1Bitmap1> b; Com<IDXGISurface> s; if (!t || FAILED (t->QueryInterface (__uuidof (IDXGISurface), s.out ()))) return b; D2D1_BITMAP_PROPERTIES1 p {}; p.pixelFormat = {DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE}; p.dpiX = p.dpiY = 96; p.bitmapOptions = target ? D2D1_BITMAP_OPTIONS_TARGET : D2D1_BITMAP_OPTIONS_NONE; d2->CreateBitmapFromDxgiSurface (s.p, &p, b.put ()); return b;
}
Com<ID2D1Bitmap1> Stage::made (const Image& i)
{
	Com<ID2D1Bitmap1> b; if (!i) return b; Image q = i; for (auto& p : q.px) { const uint32_t a = p >> 24; if (a < 255) { const auto m = [&] (int k) { return ((p >> k) & 255) * a / 255 << k; }; p = a << 24 | m (16) | m (8) | m (0); } }
	D2D1_BITMAP_PROPERTIES1 p {}; p.pixelFormat = {DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED}; p.dpiX = p.dpiY = 96; d2->CreateBitmap ({(UINT32)i.w, (UINT32)i.h}, q.px.data (), (UINT32)i.w * 4, &p, b.put ()); return b;
}
bool Stage::size (int a, int b)
{
	plain = {}; 	d2->SetTarget (nullptr); whole = {}; tex = {}; before = {}; beforeTex = {}; w = a; h = b; D3D11_TEXTURE2D_DESC d {}; d.Width = (UINT)w; d.Height = (UINT)h; d.MipLevels = d.ArraySize = 1; d.Format = DXGI_FORMAT_B8G8R8A8_UNORM; d.SampleDesc.Count = 1; d.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
	return SUCCEEDED (dev->CreateTexture2D (&d, nullptr, tex.put ())) && (tex->SetEvictionPriority (DXGI_RESOURCE_PRIORITY_MAXIMUM), whole = wrap (tex.p, true));
}
void Stage::set (const Scene& s, bool fade)
{
	compose (); scene = s; if (!fade || !tex) return; if (!beforeTex) { D3D11_TEXTURE2D_DESC d {}; tex->GetDesc (&d); if (FAILED (dev->CreateTexture2D (&d, nullptr, beforeTex.put ()))) return; before = wrap (beforeTex.p); } if (before) { ctx->CopyResource (beforeTex.p, tex.p); fadeFrom = now (); }
}
void Stage::compose () { if (plain && tex) { ctx->CopyResource (tex.p, plain.p); plain = {}; } }
void Stage::rest () { compose (); live.clear (); }
void Stage::ask (Live& l, HWND h, HMONITOR m, bool pointer)
{
	l.making = std::make_shared<Making> (); std::thread ([to = l.making, d = dev, h, m, pointer, game = l.kind == "game", name = l.kind == "window" ? l.target : std::string ()] { CoInitializeEx (nullptr, COINIT_MULTITHREADED); to->of = h || m || name.empty () ? h : findWindow (name); to->full = game && h && !m && GetForegroundWindow () == h && fillsScreen (h); if (Grab::instead) to->grab = Grab::instead (d.p); else if (m || to->full) to->grab = outGrab (d.p, m ? m : MonitorFromWindow (h, MONITOR_DEFAULTTONEAREST), m ? nullptr : h, pointer); if (!to->grab && (to->of || m)) to->grab = winGrab (d.p, to->of, m, pointer); if (to->grab && !Grab::instead) to->grab->hz = hzOf (m ? m : MonitorFromWindow (to->of, MONITOR_DEFAULTTONEAREST)); to->done = true; }).detach ();
}
void Stage::see (Live& l, const Source& s, const Game& game, bool pointer, double t) // is there something new?
{
	l.used = true; const auto& k = s.kind;
	if (k == "game" || k == "window" || k == "screen")
	{
		HWND want = nullptr; HMONITOR on = nullptr; const bool busy = l.grab || l.making;
		if (k == "game") { if (game && (s.target.empty () || _wcsicmp (wide (s.target).c_str (), game.path.c_str ()) == 0)) want = game.h; }
		else if (k == "window") want = busy ? (l.making || IsWindow (l.of) ? l.of : nullptr) : nullptr;
		else { if (t - monsAt > 1) { mons = screens (); monsAt = t; } for (const auto& m : mons) if (!on || utf8 (m.device) == s.target) on = m.h; }
		if (busy && ((l.grab && l.grab->over) || (k == "screen" ? on != l.mon : want != l.of))) { l.grab.reset (); l.making.reset (); l.of = nullptr; l.mon = nullptr; if (!want && !on) { l.bmp = {}; l.from = nullptr; l.shape = 0; } } // (one that's followed by another stays in the picture until that's there)
		if (!l.grab && !l.making && t >= l.tryAt && (want || on || k == "window")) { l.tryAt = t + 1; l.of = want; l.mon = on; ask (l, want, on, pointer); }
		if (k == "game" && l.grab && !l.mon && !l.making && !l.noOut && t >= l.tryAt && l.grab->how != std::wstring_view (L"off the screen") && GetForegroundWindow () == want && fillsScreen (want)) { l.tryAt = t + 3; ask (l, want, nullptr, pointer); } // (it's all there is to see now, so it can be read off the screen)
		if (l.making && l.making->done) { l.grab = std::move (l.making->grab); l.noOut = l.making->full && l.grab && l.grab->how != std::wstring_view (L"off the screen"); l.arrow = {}; l.shapes = 0; l.peeked = false; if (k == "window") l.of = l.making->of; l.making.reset (); if (!l.grab && (l.of || l.mon)) l.grab = copyGrab (dev.p, l.mon ? nullptr : l.of, l.mon); l.gotAt = t; l.saw = false; l.counted = 0; }
		if (!l.grab) { if (!l.making && !want && !on && l.bmp) { l.bmp = {}; l.from = nullptr; l.shape = 0; } return; }
		if (bool newer = std::exchange (l.peeked, false); newer = newer || l.grab->look (), shown_ = l.grab->at, came_ = l.grab->came, newer) { l.gotAt = t; l.saw = fresh_ = true; if (l.grab->tex.p != l.from) { l.from = l.grab->tex.p; l.bmp = wrap (l.from); } l.shape = (double)l.grab->w / l.grab->h; if (l.grab->pointed && l.shapes != l.grab->shapes) { l.shapes = l.grab->shapes; l.arrow = made (l.grab->shape); } }
		else if (k == "game" && !l.saw && !l.mon && t - l.gotAt > 2 && GetForegroundWindow () == want) { l.mon = MonitorFromWindow (want, MONITOR_DEFAULTTONEAREST); l.grab.reset (); ask (l, nullptr, l.mon, pointer); } // (some that take the whole screen over can only be seen that way)
	}
	else if (k == "camera") { if (!l.cam || (l.cam->over () && t >= l.tryAt)) { l.tryAt = t + 5; l.cam = std::make_unique<Camera> (wide (s.target)); } if (l.cam->look (l.still)) { if (l.bmp && l.bmp->GetPixelSize ().width == (UINT32)l.still.w && l.bmp->GetPixelSize ().height == (UINT32)l.still.h) l.bmp->CopyFromMemory (nullptr, l.still.px.data (), (UINT32)l.still.w * 4); else l.bmp = made (l.still); l.shape = (double)l.still.w / l.still.h; } }
	else if (k == "picture") { if (!l.bmp && t >= l.tryAt) { l.tryAt = t + 5; const Image i = decode (readFile (wide (s.target)), true); if (i && i.w <= 8192 && i.h <= 8192) { l.bmp = made (i); l.shape = (double)i.w / i.h; } } }
}
struct Song // asked for somewhere else, as Windows can take its time
{
	std::mutex lock; Playing now; std::atomic<bool> busy {false}; double at = -9;
	Playing get (double t) { if (t - at > 2 && !busy.exchange (true)) { at = t; std::thread ([this] { CoInitializeEx (nullptr, COINIT_MULTITHREADED); auto p = playing (); { std::lock_guard l (lock); now = std::move (p); } busy = false; CoUninitialize (); }).detach (); } std::lock_guard l (lock); return now; }
};
Stage::Live* Stage::only ()
{
	if (before && now () - fadeFrom < 0.3) return nullptr; const Source* one = nullptr; for (const auto& s : scene.has) if (s.shown) { if (one) return nullptr; one = &s; } if (!one || one->x != 0 || one->y != 0 || one->w != 1 || one->h != 1) return nullptr; const auto i = live.find (one->id); return i != live.end () && i->second.grab && !i->second.grab->over && i->second.saw && i->second.grab->at > 0 ? &i->second : nullptr;
}
int Stage::rate (const Game& game)
{
	if (const Live* l = only (); l && l->grab->hz) return l->grab->hz; int most = 0; const auto of = [&] (HMONITOR m) { for (const auto& s : mons) if (s.h == m) most = std::max (most, s.hz); };
	for (const auto& s : scene.has) if (s.shown) { if (s.kind == "game" && game) of (MonitorFromWindow (game.h, MONITOR_DEFAULTTONEAREST)); else if (s.kind == "screen") { HMONITOR on = nullptr; for (const auto& m : mons) if (!on || utf8 (m.device) == s.target) on = m.h; of (on); } else if (s.kind == "window") if (const auto i = live.find (s.id); i != live.end () && i->second.of) of (MonitorFromWindow (i->second.of, MONITOR_DEFAULTTONEAREST)); }
	return most ? most : mons.empty () ? 60 : mons[0].hz;
}
int Stage::hz () { const Live* l = only (); return l ? l->grab->hz : 0; }
std::array<double, Grab::STEPS> Stage::slow () { std::array<double, Grab::STEPS> v {}; if (Live* l = only ()) for (int i = 0; i < Grab::STEPS; i++) v[(size_t)i] = std::exchange (l->grab->slow[i], 0.0); return v; }
bool Stage::follows () { return only () != nullptr; }
bool Stage::peek () { Live* l = only (); if (!l) return false; if (l->grab->look ()) l->peeked = true; shown_ = l->grab->at; came_ = l->grab->came; return l->peeked; }
void Stage::draw (const Game& game, bool pointer)
{
	static Song& song = *new Song; const double t = now (); fresh_ = false; for (auto& [id, l] : live) l.used = false;
	for (const auto& s : scene.has) if (s.shown) { auto& l = live[s.id]; if (l.kind != s.kind || l.target != s.target) { l = {}; l.kind = s.kind; l.target = s.target; } see (l, s, game, pointer, t); } std::erase_if (live, [] (const auto& x) { return !x.second.used; });
	if (fresh_) seen_.fresh++; if (freshAt > 0) seen_.still = std::max (seen_.still, t - freshAt); if (fresh_ || !freshAt) freshAt = t;
	places.clear (); empty = true; plain = {};
	if (!before || now () - fadeFrom >= 0.3) // one thing, as big as the picture: it is the picture. The card's asked for one less thing, and in a game it's always this
	{
		const Source* one = nullptr; int n = 0; for (const auto& s : scene.has) if (s.shown) { one = &s; n++; } if (n == 1 && one->x == 0 && one->y == 0 && one->w == 1 && one->h == 1 && !one->left && !one->top && !one->right && !one->bottom) if (const Live& l = live[one->id]; l.bmp && l.grab && l.grab->tex && !l.grab->pointed && l.grab->tex.p == l.from && l.grab->w == w && l.grab->h == h) { plain = l.grab->tex; places[one->id] = {0, 0, 1, 1}; empty = false; return; }
	}
	d2->SetTarget (whole.p); d2->BeginDraw (); const D2D1_COLOR_F black {0, 0, 0, 1}; d2->Clear (&black); const Canvas c (d2.p); const double shape = (double)w / h;
	for (auto i = scene.has.rbegin (); i != scene.has.rend (); ++i)
	{
		const Source& s = *i; if (!s.shown) continue; Live& l = live[s.id]; const Area box {s.x, s.y, s.w, s.h}; const auto px = [&] (const Area& a) { return D2D1_RECT_F {(float)(a.x * w), (float)(a.y * h), (float)((a.x + a.w) * w), (float)((a.y + a.h) * h)}; };
		if (l.bmp) { const double cw = 1 - s.left - s.right, ch = 1 - s.top - s.bottom; const Area a = fitInside (box, l.shape * cw / ch, shape); const auto r = px (a); const auto full = l.bmp->GetPixelSize (); const struct { double width, height; } z {full.width * cw, full.height * ch}; const D2D1_RECT_F part {(float)(full.width * s.left), (float)(full.height * s.top), (float)(full.width * (1 - s.right)), (float)(full.height * (1 - s.bottom))}; const bool same = std::abs (r.right - r.left - z.width) < 1 && std::abs (r.bottom - r.top - z.height) < 1; d2->DrawBitmap (l.bmp.p, &r, 1, same ? D2D1_INTERPOLATION_MODE_NEAREST_NEIGHBOR : D2D1_INTERPOLATION_MODE_MULTI_SAMPLE_LINEAR, &part, nullptr); places[s.id] = a; empty = false;
			if (l.grab && l.grab->pointed && l.arrow) { const auto z2 = l.arrow->GetPixelSize (); const float k = (r.right - r.left) / (float)z.width, x = r.left + ((float)l.grab->px - part.left) * k, y = r.top + ((float)l.grab->py - part.top) * k; const D2D1_RECT_F to {x, y, x + (float)z2.width * k, y + (float)z2.height * k}; d2->PushAxisAlignedClip (&r, D2D1_ANTIALIAS_MODE_ALIASED); d2->DrawBitmap (l.arrow.p, &to, 1, k == 1 ? D2D1_INTERPOLATION_MODE_NEAREST_NEIGHBOR : D2D1_INTERPOLATION_MODE_LINEAR, nullptr, nullptr); d2->PopAxisAlignedClip (); } }
		else if (s.kind == "words" && !s.target.empty ())
		{
			const auto r = px (box); const std::wstring words = wide (s.target); float f = (r.bottom - r.top) * 0.6f; const float room = r.right - r.left, is = c.width (words, f, false, true); if (is > room * 0.96f && is > 0) f *= room * 0.96f / is; c.text (words, r, std::max (4.f, std::floor (f)), colour::text, false, Side::middle, true); places[s.id] = box; empty = false;
		}
		else if (s.kind == "music")
		{
			const Playing p = song.get (t); places[s.id] = box; if (!p.on) continue; const auto r = px (box); const float hh = r.bottom - r.top, f = std::floor (hh * 0.27f), pad = hh * 0.24f, want = std::max (c.width (p.title, f, true), c.width (p.artist, f)) + pad * 3, right = std::min (r.right, r.left + want);
			c.fill ({r.left, r.top, right, r.bottom}, colour::bg, 0.9f); c.fill (rect (r.left + pad, r.top + pad, std::max (2.f, hh * 0.06f), hh - pad * 2), colour::text); c.text (p.title, {r.left + pad * 2, r.top + hh * 0.14f, right - pad / 2, r.top + hh * 0.5f}, f, colour::text, true); c.text (p.artist, {r.left + pad * 2, r.top + hh * 0.5f, right - pad / 2, r.top + hh * 0.86f}, f, colour::muted); empty = false;
		}
		else places[s.id] = box;
	}
	if (const double gone = (now () - fadeFrom) / 0.3; before && gone < 1) { const D2D1_RECT_F all {0, 0, (float)w, (float)h}; d2->DrawBitmap (before.p, &all, (float)(1 - gone), D2D1_INTERPOLATION_MODE_NEAREST_NEIGHBOR, nullptr, nullptr); }
	d2->EndDraw (); d2->SetTarget (nullptr);
}
Image Stage::copy (int to)
{
	compose (); to = std::clamp (to, 2, w); const int th = std::max (2, (int)((int64_t)h * to / w)); D3D11_TEXTURE2D_DESC d {}; d.Width = (UINT)to; d.Height = (UINT)th; d.MipLevels = d.ArraySize = 1; d.Format = DXGI_FORMAT_B8G8R8A8_UNORM; d.SampleDesc.Count = 1; d.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE; Com<ID3D11Texture2D> a, b; if (FAILED (dev->CreateTexture2D (&d, nullptr, a.put ()))) return {};
	{ const auto k = wrap (a.p, true); if (!k) return {}; d2->SetTarget (k.p); d2->BeginDraw (); const D2D1_RECT_F r {0, 0, (float)to, (float)th}; d2->DrawBitmap (whole.p, &r, 1, D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC, nullptr, nullptr); const HRESULT hr = d2->EndDraw (); d2->SetTarget (nullptr); if (FAILED (hr)) return {}; }
	d.Usage = D3D11_USAGE_STAGING; d.BindFlags = 0; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ; if (FAILED (dev->CreateTexture2D (&d, nullptr, b.put ()))) return {}; ctx->CopyResource (b.p, a.p); D3D11_MAPPED_SUBRESOURCE m {}; if (FAILED (ctx->Map (b.p, 0, D3D11_MAP_READ, 0, &m))) return {};
	Image i (to, th); for (int y = 0; y < th; y++) { const auto* p = (const uint32_t*)((const char*)m.pData + (size_t)y * m.RowPitch); for (int x = 0; x < to; x++) i.at (x, y) = p[x] | 0xFF000000u; } ctx->Unmap (b.p, 0); return i;
}
} // namespace nabbed
