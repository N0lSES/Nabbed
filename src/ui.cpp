#include "ui.h"
#include <dwmapi.h>
#include <windowsx.h>
#include <cwctype>

namespace nabbed
{
Ui& Ui::get () { static Ui& u = *new Ui; return u; } // (never let go: Windows' own parts may be gone before the program is)
Ui::Ui ()
{
	D2D1CreateFactory (D2D1_FACTORY_TYPE_MULTI_THREADED, __uuidof (ID2D1Factory), nullptr, d2d.out ());
	DWriteCreateFactory (DWRITE_FACTORY_TYPE_SHARED, __uuidof (IDWriteFactory), (IUnknown**)dw.out ());
	CoCreateInstance (CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, __uuidof (IWICImagingFactory), wic.out ());
	// Its own fonts, from inside the program. (Without them, Windows' own.)
	Com<IDWriteFactory5> five; Com<IDWriteInMemoryFontFileLoader> loader; Com<IDWriteFontSetBuilder1> build; Com<IDWriteFontSet> set; Com<IDWriteFontCollection1> all;
	if (FAILED (dw.as (five)) || FAILED (five->CreateInMemoryFontFileLoader (loader.put ())) || FAILED (five->RegisterFontFileLoader (loader.p)) || FAILED (five->CreateFontSetBuilder (build.put ()))) return;
	int n = 0;
	for (const wchar_t* f : {L"SpaceMono-Regular.ttf", L"SpaceMono-Bold.ttf", L"Michroma-Regular.ttf", L"IBMVGA-Nabbit.ttf"})
	{
		const HRSRC r = FindResourceW (nullptr, f, RT_RCDATA); if (!r) return;
		Com<IDWriteFontFile> file;
		if (SUCCEEDED (loader->CreateInMemoryFontFileReference (five.p, LockResource (LoadResource (nullptr, r)), SizeofResource (nullptr, r), nullptr, file.put ())) && SUCCEEDED (build->AddFontFile (file.p))) n++;
	}
	if (n == 4 && SUCCEEDED (build->CreateFontSet (set.put ())) && SUCCEEDED (five->CreateFontCollectionFromFontSet (set.p, all.put ()))) all.as (fonts);
}
IDWriteTextFormat* Ui::format (int display, float size, bool bold) // display: 1 titles, 2 the letters drawn on a shot
{
	// (made of 16 lines: sharp at 16, 32, 48... so a size near one of those becomes it)
	if (!display) { size *= 1.28f; const float whole = std::max (16.f, std::round (size / 16) * 16); size = std::abs (size - whole) <= whole * 0.16f ? whole : std::round (size); bold = false; }
	auto& f = formats[{display, (int)std::lround (size * 8), bold}];
	if (!f)
	{
		dw->CreateTextFormat (fonts ? (display == 1 ? L"Michroma" : display ? L"Space Mono" : L"Nabbit VGA") : L"Consolas", fonts.p, bold ? DWRITE_FONT_WEIGHT_BOLD : DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size, L"en-us", f.put ());
		if (f) { f->SetWordWrapping (DWRITE_WORD_WRAPPING_NO_WRAP); f->SetParagraphAlignment (DWRITE_PARAGRAPH_ALIGNMENT_CENTER); }
	}
	return f.p;
}
ID2D1PathGeometry* Ui::path (const wchar_t* d)
{
	auto& g = paths[d]; if (g) return g.p;
	Com<ID2D1GeometrySink> k; if (FAILED (d2d->CreatePathGeometry (g.put ())) || FAILED (g->Open (k.put ()))) return nullptr;
	float x = 0, y = 0, sx = 0, sy = 0; bool open = false; wchar_t c = 0; const wchar_t* p = d;
	const auto num = [&] { while (*p == L' ' || *p == L',') p++; wchar_t* e = nullptr; const wchar_t* b = p; bool dot = false; const wchar_t* q = p; if (*q == L'-') q++; while (iswdigit (*q) || (*q == L'.' && !dot)) { if (*q == L'.') dot = true; q++; } const float v = (float)wcstod (std::wstring (b, q).c_str (), &e); p = q > b ? q : b + 1; return v; };
	while (*p)
	{
		while (*p == L' ' || *p == L',') p++;
		if (!*p) break;
		if (iswalpha (*p)) c = *p++;
		const bool r = iswlower (c); const float ox = r ? x : 0, oy = r ? y : 0;
		switch (towlower (c))
		{
			case L'm': if (open) k->EndFigure (D2D1_FIGURE_END_OPEN); x = ox + num (); y = oy + num (); sx = x; sy = y; k->BeginFigure ({x, y}, D2D1_FIGURE_BEGIN_FILLED); open = true; c = r ? L'l' : L'L'; break;
			case L'l': x = ox + num (); y = oy + num (); k->AddLine ({x, y}); break;
			case L'h': x = ox + num (); k->AddLine ({x, y}); break;
			case L'v': y = oy + num (); k->AddLine ({x, y}); break;
			case L'c': { D2D1_BEZIER_SEGMENT b; b.point1.x = ox + num (); b.point1.y = oy + num (); b.point2.x = ox + num (); b.point2.y = oy + num (); x = ox + num (); y = oy + num (); b.point3 = {x, y}; k->AddBezier (b); break; }
			case L'z': k->EndFigure (D2D1_FIGURE_END_CLOSED); open = false; x = sx; y = sy; break;
			default: p++;
		}
	}
	if (open) k->EndFigure (D2D1_FIGURE_END_OPEN);
	k->Close ();
	return g.p;
}

static constexpr int BAYER[8][8] = {{0, 32, 8, 40, 2, 34, 10, 42}, {48, 16, 56, 24, 50, 18, 58, 26}, {12, 44, 4, 36, 14, 46, 6, 38}, {60, 28, 52, 20, 62, 30, 54, 22}, {3, 35, 11, 43, 1, 33, 9, 41}, {51, 19, 59, 27, 49, 17, 57, 25}, {15, 47, 7, 39, 13, 45, 5, 37}, {63, 31, 55, 23, 61, 29, 53, 21}};
void Canvas::block (D2D1_RECT_F r, float s, bool hot) const
{
	const float p = std::max (1.f, std::round (2 * s)); const int w = (int)((r.right - r.left) / p), h = (int)((r.bottom - r.top) / p), edge = std::min (14, w / 3); if (w < 4 || h < 4) return;
	const auto body = brush (hot ? colour::text : colour::light), light = brush (colour::white), dark = brush (0xB4B4AF); if (!body || !light || !dark) return;
	const auto cell = [&] (int x, int y, int n, ID2D1Brush* b) { const D2D1_RECT_F q {r.left + (float)x * p, r.top + (float)y * p, r.left + (float)(x + n) * p, std::min (r.bottom, r.top + (float)(y + 1) * p)}; rt->FillRectangle (&q, b); };
	const D2D1_RECT_F all {r.left, r.top, r.left + (float)(w - edge) * p, r.bottom}; rt->FillRectangle (&all, body.p);
	for (int y = 0; y < h; y++) for (int x = w - edge; x < w; x++) if ((float)BAYER[y & 7][x & 7] / 64 < 1 - ((float)(x - w + edge) + 0.5f) / (float)edge) cell (x, y, 1, body.p);
	for (int k = 0; k < 2; k++) for (int x = 0; x < w - edge; x++) { if (BAYER[k][x & 7] < 40 - k * 24) cell (x, k, 1, light.p); if (BAYER[k][x & 7] < 40 - k * 24) cell (x, h - 1 - k, 1, dark.p); }
	for (int k = 0; k < 2; k++) for (int y = 0; y < h; y++) if (BAYER[y & 7][k] < 40 - k * 24) cell (k, y, 1, light.p);
}
void Canvas::picked (D2D1_RECT_F r, float s) const
{
	const float p = std::max (1.f, std::round (2 * s)); const int w = (int)((r.right - r.left - (r.right - r.left > 56 * s ? 24 : 14) * s) / p), tail = w > 80 ? w / 6 : std::min (8, w / 3); if (w < 4) return; const auto b = brush (colour::text); if (!b) return;
	const float x0 = std::round ((r.left + r.right - (float)w * p) / 2), y0 = std::round (r.bottom - 3 * p - 2 * s);
	const auto put = [&] (int x, int y, int n) { const D2D1_RECT_F q {x0 + (float)x * p, y0 + (float)y * p, x0 + (float)(x + n) * p, y0 + (float)(y + 1) * p}; rt->FillRectangle (&q, b.p); };
	for (int y = 0; y < 3; y++) { put (y == 0 ? 1 : 0, y, w - tail - (y == 0 ? 1 : 0)); for (int x = w - tail; x < w; x++) if ((float)BAYER[y & 7][x & 7] / 64 < 1 - ((float)(x - w + tail) + 0.5f) / (float)tail) put (x, y, 1); }
}
Com<ID2D1SolidColorBrush> Canvas::brush (uint32_t c, float a) const
{
	Com<ID2D1SolidColorBrush> b; const D2D1_COLOR_F f {(float)((c >> 16) & 255) / 255, (float)((c >> 8) & 255) / 255, (float)(c & 255) / 255, a};
	rt->CreateSolidColorBrush (&f, nullptr, b.put ());
	return b;
}
void Canvas::fill (D2D1_RECT_F r, uint32_t c, float a) const { if (r.right > r.left && r.bottom > r.top) if (const auto b = brush (c, a)) rt->FillRectangle (&r, b.p); }
void Canvas::frame (D2D1_RECT_F r, uint32_t c, float w, float a) const { r.left += w / 2; r.top += w / 2; r.right -= w / 2; r.bottom -= w / 2; if (const auto b = brush (c, a)) rt->DrawRectangle (&r, b.p, w); }
void Canvas::text (const std::wstring& t, D2D1_RECT_F r, float size, uint32_t c, bool bold, Side side, int display) const
{
	IDWriteTextFormat* f = Ui::get ().format (display, size, bold); const auto b = brush (c); if (!f || !b) return;
	f->SetTextAlignment (side == Side::left ? DWRITE_TEXT_ALIGNMENT_LEADING : side == Side::right ? DWRITE_TEXT_ALIGNMENT_TRAILING : DWRITE_TEXT_ALIGNMENT_CENTER);
	rt->DrawText (t.c_str (), (UINT32)t.size (), f, &r, b.p, D2D1_DRAW_TEXT_OPTIONS_CLIP);
}
float Canvas::width (const std::wstring& t, float size, bool bold, int display) const
{
	Com<IDWriteTextLayout> l; DWRITE_TEXT_METRICS m {}; IDWriteTextFormat* f = Ui::get ().format (display, size, bold);
	if (!f || FAILED (Ui::get ().dw->CreateTextLayout (t.c_str (), (UINT32)t.size (), f, 1e5f, 1e3f, l.put ()))) return 0;
	f->SetTextAlignment (DWRITE_TEXT_ALIGNMENT_LEADING); l->SetTextAlignment (DWRITE_TEXT_ALIGNMENT_LEADING); l->GetMetrics (&m);
	return m.widthIncludingTrailingWhitespace;
}
void Canvas::icon (const wchar_t* d, D2D1_RECT_F r, float size, uint32_t c) const // (drawn on a 24 × 24 square)
{
	ID2D1PathGeometry* g = Ui::get ().path (d); const auto b = brush (c); if (!g || !b) return;
	D2D1_MATRIX_3X2_F was; rt->GetTransform (&was); const float k = size / 24;
	D2D1_MATRIX_3X2_F m {}; m._11 = m._22 = k; m._31 = std::round ((r.left + r.right - size) / 2) + was._31; m._32 = std::round ((r.top + r.bottom - size) / 2) + was._32;
	rt->SetTransform (&m); rt->DrawGeometry (g, b.p, 1.8f); rt->SetTransform (&was);
}
void Canvas::blend (D2D1_RECT_F r, const std::vector<std::pair<uint32_t, float>>& to, bool down) const
{
	std::vector<D2D1_GRADIENT_STOP> v; for (size_t i = 0; i < to.size (); i++) v.push_back ({(float)i / (float)(to.size () - 1), {(float)((to[i].first >> 16) & 255) / 255, (float)((to[i].first >> 8) & 255) / 255, (float)(to[i].first & 255) / 255, to[i].second}});
	Com<ID2D1GradientStopCollection> k; Com<ID2D1LinearGradientBrush> b; D2D1_LINEAR_GRADIENT_BRUSH_PROPERTIES p {{r.left, r.top}, down ? D2D1_POINT_2F {r.left, r.bottom} : D2D1_POINT_2F {r.right, r.top}};
	if (FAILED (rt->CreateGradientStopCollection (v.data (), (UINT32)v.size (), D2D1_GAMMA_2_2, D2D1_EXTEND_MODE_CLAMP, k.put ())) || FAILED (rt->CreateLinearGradientBrush (&p, nullptr, k.p, b.put ()))) return;
	rt->FillRectangle (&r, b.p);
}
Com<ID2D1Bitmap> Canvas::bitmap (const Image& i, Box b) const
{
	Com<ID2D1Bitmap> o; b = b.cut ({0, 0, i.w, i.h}); if (!b.w || !b.h) return o;
	D2D1_BITMAP_PROPERTIES p {}; p.pixelFormat = {DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE}; p.dpiX = p.dpiY = 96;
	const D2D1_SIZE_U z {(UINT32)b.w, (UINT32)b.h}; const void* from = &i.px[(size_t)b.y * i.w + b.x];
	if (FAILED (rt->CreateBitmap (z, from, (UINT32)i.w * 4, &p, o.put ()))) { p.pixelFormat.alphaMode = D2D1_ALPHA_MODE_PREMULTIPLIED; rt->CreateBitmap (z, from, (UINT32)i.w * 4, &p, o.put ()); }
	return o;
}
Com<ID2D1Bitmap> Canvas::bitmap (const Image& i) const { return bitmap (i, {0, 0, i.w, i.h}); }

Image picture (int w, int h, const std::function<void (Canvas&)>& draw, const Image* under)
{
	Image out = under ? *under : Image (w, h); auto& u = Ui::get (); Com<IWICBitmap> b; Com<ID2D1RenderTarget> rt;
	if (FAILED (u.wic->CreateBitmapFromMemory ((UINT)w, (UINT)h, GUID_WICPixelFormat32bppPBGRA, (UINT)w * 4, (UINT)(out.px.size () * 4), (BYTE*)out.px.data (), b.put ()))) return out;
	D2D1_RENDER_TARGET_PROPERTIES p {}; p.pixelFormat = {DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED}; p.dpiX = p.dpiY = 96;
	if (FAILED (u.d2d->CreateWicBitmapRenderTarget (b.p, &p, rt.put ()))) return out;
	Canvas c (rt.p); rt->SetTextAntialiasMode (D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
	rt->BeginDraw (); if (under) { const auto all = rect (0, 0, (float)w, (float)h); if (const auto m = c.bitmap (*under)) rt->DrawBitmap (m.p, &all, 1, D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR, nullptr); }
	draw (c);
	if (FAILED (rt->EndDraw ())) return out;
	b->CopyPixels (nullptr, (UINT)w * 4, (UINT)(out.px.size () * 4), (BYTE*)out.px.data ());
	for (auto& x : out.px) x |= 0xFF000000u;
	return out;
}

Surface::~Surface () { if (hwnd) { SetWindowLongPtrW (hwnd, GWLP_USERDATA, 0); DestroyWindow (hwnd); } }
bool Surface::create (const wchar_t* title, Box b, DWORD ex, bool bar)
{
	static const ATOM once = [] { WNDCLASSEXW c {}; c.cbSize = sizeof c; c.style = CS_DBLCLKS; c.lpfnWndProc = proc; c.hInstance = GetModuleHandleW (nullptr); c.lpszClassName = L"NabbedSurface"; c.hIcon = LoadIconW (c.hInstance, MAKEINTRESOURCEW (1)); return RegisterClassExW (&c); } ();
	if (!once) return false;
	hwnd = CreateWindowExW (ex | (bar ? 0 : WS_EX_TOOLWINDOW), L"NabbedSurface", title, WS_POPUP, b.x, b.y, b.w, b.h, nullptr, nullptr, GetModuleHandleW (nullptr), this);
	if (!hwnd) return false;
	const BOOL yes = TRUE; DwmSetWindowAttribute (hwnd, DWMWA_TRANSITIONS_FORCEDISABLED, &yes, sizeof yes);
	return true;
}
void Surface::close () { if (hwnd) { ShowWindow (hwnd, SW_HIDE); PostMessageW (hwnd, WM_CLOSE, 0, 0); } }
void Surface::drawNow ()
{
	if (!hwnd) return;
	RECT r; GetClientRect (hwnd, &r); const D2D1_SIZE_U z {(UINT32)std::max (1L, r.right), (UINT32)std::max (1L, r.bottom)};
	if (!rt)
	{
		D2D1_RENDER_TARGET_PROPERTIES p {}; p.dpiX = p.dpiY = 96; D2D1_HWND_RENDER_TARGET_PROPERTIES w {}; w.hwnd = hwnd; w.pixelSize = z; w.presentOptions = D2D1_PRESENT_OPTIONS_IMMEDIATELY;
		if (FAILED (Ui::get ().d2d->CreateHwndRenderTarget (&p, &w, rt.put ()))) return;
		rt->SetTextAntialiasMode (D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE); newTarget ();
	}
	else if (const auto now = rt->GetPixelSize (); now.width != z.width || now.height != z.height) rt->Resize (&z);
	Canvas c (rt.p); rt->BeginDraw (); drawOn (c);
	if (FAILED (rt->EndDraw ())) { rt = {}; newTarget (); redraw (); }
}
LRESULT CALLBACK Surface::proc (HWND h, UINT m, WPARAM w, LPARAM l)
{
	if (m == WM_NCCREATE) { auto* t = (Surface*)((CREATESTRUCTW*)l)->lpCreateParams; t->hwnd = h; SetWindowLongPtrW (h, GWLP_USERDATA, (LONG_PTR)t); return DefWindowProcW (h, m, w, l); }
	auto* t = (Surface*)GetWindowLongPtrW (h, GWLP_USERDATA); if (!t) return DefWindowProcW (h, m, w, l);
	LRESULT r = 0; if (t->message (m, w, l, r)) return r;
	switch (m)
	{
		case WM_PAINT: { PAINTSTRUCT p; BeginPaint (h, &p); t->drawNow (); EndPaint (h, &p); return 0; }
		case WM_ERASEBKGND: return 1;
		case WM_MOUSEMOVE:
			t->mx = (float)GET_X_LPARAM (l); t->my = (float)GET_Y_LPARAM (l);
			if (!t->leaving) { TRACKMOUSEEVENT e {sizeof e, TME_LEAVE, h, 0}; t->leaving = TrackMouseEvent (&e); }
			t->moved (); t->redraw (); return 0;
		case WM_MOUSELEAVE: t->leaving = false; t->mx = t->my = -1; t->left (); t->redraw (); return 0;
		case WM_LBUTTONDBLCLK:
		case WM_LBUTTONDOWN:
		{
			t->mx = (float)GET_X_LPARAM (l); t->my = (float)GET_Y_LPARAM (l); t->pressed = true; t->heldAt = -1;
			const Hit* q = t->under (); if (q && !q->drag) t->heldAt = (int)(q - t->hits.data ()); else { SetCapture (h); t->down (); }
			t->redraw (); return 0;
		}
		case WM_LBUTTONUP:
		{
			t->mx = (float)GET_X_LPARAM (l); t->my = (float)GET_Y_LPARAM (l); const int at = t->heldAt; t->heldAt = -1; const bool was = t->pressed; t->pressed = false;
			if (at >= 0) { const Hit* q = t->under (); if (q && (int)(q - t->hits.data ()) == at && q->go) { const auto go = q->go; t->redraw (); go (); return 0; } }
			else if (was) { if (GetCapture () == h) ReleaseCapture (); t->up (); }
			t->redraw (); return 0;
		}
		case WM_CLOSE: DestroyWindow (h); return 0;
		case WM_NCDESTROY: SetWindowLongPtrW (h, GWLP_USERDATA, 0); t->hwnd = nullptr; t->rt = {}; t->closed (); return 0;
		default: return DefWindowProcW (h, m, w, l);
	}
}
} // namespace nabbed
