#include "ingame.h"

namespace nabbed
{
static constexpr DWORD OVER = WS_EX_TOPMOST | WS_EX_NOACTIVATE; static void leaveOut (HWND h) { SetWindowDisplayAffinity (h, 0x11); } // (not in recordings of the screen)
Spot spotFor (HWND g)
{
	HMONITOR m; if (g) m = MonitorFromWindow (g, MONITOR_DEFAULTTONEAREST); else { POINT p {}; GetCursorPos (&p); m = MonitorFromPoint (p, MONITOR_DEFAULTTONEAREST); } MONITORINFO i {}; i.cbSize = sizeof i; GetMonitorInfoW (m, &i);
	using F = HRESULT (WINAPI*) (HMONITOR, int, UINT*, UINT*); static const auto f = (F)(void*)GetProcAddress (LoadLibraryExW (L"shcore.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32), "GetDpiForMonitor"); UINT x = 96, y = 96; if (f) f (m, 0, &x, &y); return {Box::of (g ? i.rcMonitor : i.rcWork), (float)x / 96};
}
bool Note::show (const Spot& p)
{
	s = p.scale; Box b = size (); b.x = p.box.right () - b.w - (int)(24 * s); b.y = p.box.y + (int)(24 * s); if (!create (L"Nabbed", b, OVER | WS_EX_TRANSPARENT | WS_EX_LAYERED)) return false; SetLayeredWindowAttributes (hwnd, 0, 255, LWA_ALPHA); leaveOut (hwnd); drawNow (); ShowWindow (hwnd, SW_SHOWNOACTIVATE); SetTimer (hwnd, 1, 3000, nullptr); return true;
}
void Note::paint (Canvas& c)
{
	const float w = 380 * s, h = 82 * s; const auto all = rect (0, 0, w, h); c.fill (all, colour::bg); float x = 16 * s; if (look) { if (!shown) shown = c.bitmap (look); const float iw = 128 * s, is = (float)look.w / (float)look.h, ww = std::max (iw, h * is), hh = ww / is; const auto to = rect ((iw - ww) / 2, (h - hh) / 2, ww, hh), in_ = rect (0, 0, iw, h); if (shown) { c.rt->PushAxisAlignedClip (&in_, D2D1_ANTIALIAS_MODE_ALIASED); c.rt->DrawBitmap (shown.p, &to, 1, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, nullptr); c.rt->PopAxisAlignedClip (); } x += iw; }
	c.text (head, {x, 14 * s, w - 12 * s, 40 * s}, 15 * s, colour::text, true); c.text (text, {x, 42 * s, w - 10 * s, 64 * s}, 12 * s, colour::muted); c.frame (all, colour::strong, std::max (1.f, std::floor (s))); c.fill (rect (w - 4 * s, 0, 4 * s, h), colour::text);
}
bool Note::message (UINT m, WPARAM, LPARAM, LRESULT& r) { r = 0; if (m == WM_MOUSEACTIVATE) { r = MA_NOACTIVATE; return true; } if (m == WM_TIMER) { close (); return true; } return false; }
bool Dot::show (const Spot& p) { s = p.scale; Box b = size (); b.x = p.box.x + (int)(24 * s); b.y = p.box.y + (int)(24 * s); if (!create (L"Nabbed is recording", b, OVER | WS_EX_TRANSPARENT | WS_EX_LAYERED)) return false; SetLayeredWindowAttributes (hwnd, 0, 220, LWA_ALPHA); leaveOut (hwnd); drawNow (); ShowWindow (hwnd, SW_SHOWNOACTIVATE); return true; }
void Dot::paint (Canvas& c) { const float w = 128 * s, h = 34 * s; c.fill (rect (0, 0, w, h), colour::bg); const D2D1_ELLIPSE e {{18 * s, h / 2}, 5.5f * s, 5.5f * s}; c.rt->FillEllipse (&e, c.brush (colour::text).p); c.text (text, {34 * s, 0, w - 8 * s, h}, 13 * s, colour::text, true); }
bool Dot::message (UINT m, WPARAM, LPARAM, LRESULT& r) { if (m == WM_MOUSEACTIVATE) { r = MA_NOACTIVATE; return true; } return false; }
bool Menu::show (const Spot& p, bool c)
{
	clock = c; s = p.scale; Box b = size (); if (clock) { POINT q; GetCursorPos (&q); b.x = std::clamp ((int)q.x - b.w + (int)(20 * s), p.box.x, p.box.right () - b.w); b.y = std::clamp ((int)q.y - b.h, p.box.y, p.box.bottom () - b.h); at = SIZE_MAX; } else { b.x = p.box.x + (p.box.w - b.w) / 2; b.y = p.box.bottom () - b.h - (int)(84 * s); }
	if (!create (L"Nabbed", b, clock ? WS_EX_TOPMOST : OVER)) return false; leaveOut (hwnd); drawNow (); ShowWindow (hwnd, clock ? SW_SHOW : SW_SHOWNOACTIVATE); if (clock) SetForegroundWindow (hwnd); return true;
}
void Menu::step (int by) { const int n = (int)rows.size (); at = at >= rows.size () ? (by > 0 ? 0 : (size_t)n - 1) : (size_t)(((int)at + by + n) % n); redraw (); }
void Menu::enter () { if (at < rows.size ()) { const auto go = rows[at].go; close (); if (go) go (); } }
void Menu::moved () { const float y = (my - 52 * s) / (48 * s); if (y >= 0 && (size_t)y < rows.size ()) at = (size_t)y; }
void Menu::paint (Canvas& c)
{
	const auto z = size (); const float w = (float)z.w, h = (float)z.h; const auto all = rect (0, 0, w, h); c.fill (all, colour::bg); c.text (L"Nabbed", {18 * s, 0, w / 2, 52 * s}, 15 * s, colour::text, true, Side::left, 1); c.text (hint, {w / 3, 0, w - 18 * s, 52 * s}, 12 * s, colour::muted, false, Side::right); c.fill (rect (0, 52 * s - 1, w, 1), colour::line);
	for (size_t i = 0; i < rows.size (); i++) { const auto r = rect (0, (52 + 48 * (float)i) * s, w, 48 * s); if (i == at) c.block (r, s, false); else c.fill (rect (0, r.bottom - 1, w, 1), colour::line); c.text (rows[i].name, {18 * s, r.top, w * 0.7f, r.bottom}, 13 * s, i == at ? colour::ink : colour::text, true); c.text (rows[i].keys, {w * 0.5f, r.top, w - (i == at ? 34 : 18) * s, r.bottom}, 12 * s, i == at ? colour::ink : colour::text, false, Side::right); hit (r, [this, i] { at = i; enter (); }); } c.frame (all, colour::strong, std::max (1.f, std::floor (s)));
}
bool Menu::message (UINT m, WPARAM w, LPARAM, LRESULT& r)
{
	r = 0; if (m == WM_MOUSEACTIVATE && !clock) { r = MA_NOACTIVATE; return true; } if (clock && m == WM_ACTIVATE && LOWORD (w) == WA_INACTIVE) { close (); return true; } if (m == WM_KEYDOWN) { if (w == VK_ESCAPE) close (); else if (w == VK_UP) step (-1); else if (w == VK_DOWN) step (1); else if (w == VK_RETURN) enter (); return true; } return false;
}
} // namespace nabbed
