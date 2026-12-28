#include "web.h"
#ifdef NO_WEB
namespace nabbed::web
{
void open (Host, const std::wstring&) {}
void send (const json&) {}
bool isOpen () { return false; }
void dark () {}
HWND window () { return nullptr; }
void hide (bool) {}
void close () {}
void pictures (const fs::path&, std::vector<Step>, std::function<void (int)> d) { d (0); }
} // namespace nabbed::web
#else
#include <dwmapi.h>
#include <shellapi.h>
#include <shlwapi.h>
#include "image.h"
#include <wrl.h>
#include "WebView2.h"
#include "WebView2EnvironmentOptions.h"
using Microsoft::WRL::Callback;
using Microsoft::WRL::ComPtr;

namespace nabbed::web
{
static const wchar_t* const HOME = L"https://nabbed.nabbit/";
static Host host; static HWND win; static ComPtr<ICoreWebView2Environment> env; static ComPtr<ICoreWebView2Controller> ctl; static ComPtr<ICoreWebView2> view;
static std::wstring page; static fs::path shots; static std::function<void (int)> shotsDone; static int shot = 0; static RECT place {}; static int cures = 0; static bool soft = false, told = false;
enum { LOOK = 3 }; // the timer that sees whether the page is really there

static void fit () { if (ctl) { RECT r; GetClientRect (win, &r); ctl->put_Bounds (r); } }
static void say (const std::wstring& t) { if (host.log) host.log (L"window: " + t); }
static void lookIn (UINT ms) { if (win) SetTimer (win, LOOK, ms, nullptr); }
static void make ();
// The page can be running with nothing of it on the screen: what draws it is a program of its own, that can stop when a game has had the graphics card to
// itself for long. Nobody says so. But a page always has words on it, so a window that's all one colour isn't showing it
static bool blank ()
{
	RECT r {}; GetClientRect (win, &r); const int w = r.right, h = r.bottom; if (w < 50 || h < 50) return false; RECT v {}; if (const HWND x = FindWindowExW (win, nullptr, L"NabbedView", nullptr); x && IsWindowVisible (x)) { GetWindowRect (x, &v); MapWindowPoints (nullptr, win, (POINT*)&v, 2); }
	const HDC s = GetDC (win), d = CreateCompatibleDC (s); BITMAPINFO b {}; b.bmiHeader = {sizeof (BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB}; void* p = nullptr; const HBITMAP m = CreateDIBSection (d, &b, DIB_RGB_COLORS, &p, nullptr, 0); if (!m) { DeleteDC (d); ReleaseDC (win, s); return false; } const HGDIOBJ o = SelectObject (d, m); const bool got = PrintWindow (win, d, 3 /* the inside, whoever drew it */); GdiFlush ();
	int other = 0, seen = 0; for (int y = 0; got && y < h; y++) for (int x = 0; x < w; x++) { if (x >= v.left && x < v.right && y >= v.top && y < v.bottom) continue; seen++; other += (((const uint32_t*)p)[(size_t)y * (size_t)w + (size_t)x] & 0xFFFFFF) != 0x1C1C1B; } SelectObject (d, o); DeleteObject (m); DeleteDC (d); ReleaseDC (win, s); return got && seen > 2000 && other < 200;
}
static void check ()
{
	if (!win || !ctl || IsIconic (win) || !IsWindowVisible (win)) return; if (!blank ()) { if (cures) say (L"drawn again"); else if (!told) say (L"drawn"); told = true; cures = 0; return; } if (cures > 2) return; cures++;
	if (cures == 1) { say (L"nothing of it is on the screen. Asking for it again"); ctl->put_IsVisible (FALSE); ctl->put_IsVisible (TRUE); RECT r; GetClientRect (win, &r); r.bottom--; ctl->put_Bounds (r); fit (); }
	else { say (cures == 2 ? L"still nothing. Making it again" : L"still nothing. Making it again, without the graphics card"); ctl->Close (); view.Reset (); ctl.Reset (); if (cures == 3) { soft = true; env.Reset (); } make (); }
	lookIn (cures == 1 ? 2000 : 6000);
}
static void fail (const wchar_t* what, HRESULT hr)
{
	if (shotsDone) { writeFile (shots / L"why.txt", [&] { const auto s = utf8 (what); return std::vector<uint8_t> (s.begin (), s.end ()); } ()); const auto d = shotsDone; shotsDone = nullptr; d (1); return; }
	wchar_t code[32]; swprintf (code, 32, L" (%08lX)", (unsigned long)hr);
	if (MessageBoxW (win, (std::wstring (what) + L"\n\nThis window needs Microsoft's WebView2, which most PCs already have. Get it now?" + code).c_str (), L"Nabbed", MB_YESNO | MB_ICONWARNING) == IDYES) ShellExecuteW (nullptr, L"open", L"https://go.microsoft.com/fwlink/p/?LinkId=2124703", nullptr, nullptr, SW_SHOWNORMAL);
	close ();
}
static HRESULT serve (ICoreWebView2WebResourceRequestedEventArgs* a)
{
	ComPtr<ICoreWebView2WebResourceRequest> q; LPWSTR uri = nullptr; a->get_Request (&q); q->get_Uri (&uri); std::wstring name = uri ? uri : L""; CoTaskMemFree (uri);
	name = name.substr (std::min (name.size (), wcslen (HOME))); name = name.substr (0, name.find_first_of (L"?#")); if (name.empty ()) name = L"index.html";
	ComPtr<ICoreWebView2WebResourceResponse> reply; ComPtr<IStream> body; std::wstring type;
	if (name.rfind (L"look/", 0) == 0) { const auto d = host.picture (utf8 (name.substr (5)), type); if (!d.empty ()) body.Attach (SHCreateMemStream (d.data (), (UINT)d.size ())); }
	else if (const HRSRC r = FindResourceW (nullptr, name.c_str (), RT_RCDATA))
	{
		body.Attach (SHCreateMemStream ((const BYTE*)LockResource (LoadResource (nullptr, r)), SizeofResource (nullptr, r))); const auto x = fs::path (name).extension ().wstring ();
		type = x == L".html" ? L"text/html; charset=utf-8" : x == L".css" ? L"text/css; charset=utf-8" : x == L".js" ? L"text/javascript; charset=utf-8" : L"font/ttf";
	}
	if (!body) env->CreateWebResourceResponse (nullptr, 404, L"Not found", L"", &reply);
	else env->CreateWebResourceResponse (body.Get (), 200, L"OK", (L"Content-Type: " + type + L"\nCache-Control: no-store\nContent-Security-Policy: default-src 'none'; script-src 'self'; style-src 'self' 'unsafe-inline'; img-src 'self' data: https://*.nabbit; media-src https://*.nabbit; font-src 'self' data:").c_str (), &reply);
	return a->put_Response (reply.Get ());
}
static std::vector<Step> steps;
static void nextShot ()
{
	if (shot >= (int)steps.size ()) { const auto d = shotsDone; shotsDone = nullptr; if (d) d (0); return; }
	view->ExecuteScript (steps[(size_t)shot].script.c_str (), nullptr); SetTimer (win, 2, (UINT)steps[(size_t)shot].wait, nullptr);
}
static HRESULT ready (HRESULT hr, ICoreWebView2Controller* c)
{
	if (!win) { if (c) c->Close (); return S_OK; }
	if (FAILED (hr) || !c) { fail (L"The window couldn't be drawn.", hr); return S_OK; }
	ctl = c; ctl->get_CoreWebView2 (&view);
	ComPtr<ICoreWebView2Controller2> two; if (SUCCEEDED (ctl.As (&two))) two->put_DefaultBackgroundColor ({255, 28, 28, 27});
	ComPtr<ICoreWebView2Settings> s; view->get_Settings (&s); s->put_AreDefaultContextMenusEnabled (FALSE); s->put_IsStatusBarEnabled (FALSE); s->put_IsZoomControlEnabled (FALSE); s->put_AreHostObjectsAllowed (FALSE);
#ifdef NDEBUG
	s->put_AreDevToolsEnabled (FALSE);
#endif
	ComPtr<ICoreWebView2Settings3> s3; if (SUCCEEDED (s.As (&s3))) s3->put_AreBrowserAcceleratorKeysEnabled (FALSE);
	view->AddWebResourceRequestedFilter (L"https://nabbed.nabbit/*", COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL);
	view->add_WebResourceRequested (Callback<ICoreWebView2WebResourceRequestedEventHandler> ([] (ICoreWebView2*, ICoreWebView2WebResourceRequestedEventArgs* a) { return serve (a); }).Get (), nullptr);
	view->add_WebMessageReceived (Callback<ICoreWebView2WebMessageReceivedEventHandler> ([] (ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs* a) -> HRESULT {
		LPWSTR t = nullptr; if (FAILED (a->get_WebMessageAsJson (&t)) || !t) return S_OK;
		const auto j = json::parse (utf8 (t), nullptr, false); CoTaskMemFree (t); if (!j.is_object ()) return S_OK;
		if (j.value ("t", json ()) == "hello") lookIn (2000); if (j.value ("t", json ()) == "hello") send ({{"t", "page"}, {"page", utf8 (page)}});
		host.heard (j); return S_OK;
	}).Get (), nullptr);
	view->add_NavigationStarting (Callback<ICoreWebView2NavigationStartingEventHandler> ([] (ICoreWebView2*, ICoreWebView2NavigationStartingEventArgs* a) -> HRESULT { LPWSTR u = nullptr; a->get_Uri (&u); if (!u || std::wstring (u).rfind (HOME, 0) != 0) a->put_Cancel (TRUE); CoTaskMemFree (u); return S_OK; }).Get (), nullptr);
	view->add_NewWindowRequested (Callback<ICoreWebView2NewWindowRequestedEventHandler> ([] (ICoreWebView2*, ICoreWebView2NewWindowRequestedEventArgs* a) -> HRESULT { return a->put_Handled (TRUE); }).Get (), nullptr);
	view->add_ProcessFailed (Callback<ICoreWebView2ProcessFailedEventHandler> ([] (ICoreWebView2*, ICoreWebView2ProcessFailedEventArgs* a) -> HRESULT { COREWEBVIEW2_PROCESS_FAILED_KIND k {}; a->get_ProcessFailedKind (&k); say (L"a part of what draws it stopped (" + std::to_wstring ((int)k) + L")"); if (win) PostMessageW (win, WM_APP + 1, (WPARAM)k, 0); return S_OK; }).Get (), nullptr);
	if (shotsDone) view->add_NavigationCompleted (Callback<ICoreWebView2NavigationCompletedEventHandler> ([] (ICoreWebView2*, ICoreWebView2NavigationCompletedEventArgs* a) -> HRESULT { BOOL ok = FALSE; a->get_IsSuccess (&ok); if (ok) nextShot (); else fail (L"The pages didn't load.", E_FAIL); return S_OK; }).Get (), nullptr);
	ComPtr<ICoreWebView2_3> three; if (SUCCEEDED (view.As (&three))) for (const auto& [name, at] : host.folders) { std::error_code no; fs::create_directories (at, no); three->SetVirtualHostNameToFolderMapping (name.c_str (), at.c_str (), COREWEBVIEW2_HOST_RESOURCE_ACCESS_KIND_DENY_CORS); } // (only counts for pages opened after it)
	fit (); view->Navigate (HOME); return S_OK;
}
static LRESULT CALLBACK proc (HWND h, UINT m, WPARAM w, LPARAM l)
{
	switch (m)
	{
		case WM_SIZE: fit (); if (host.sized) host.sized (w != SIZE_MINIMIZED); if (ctl) ctl->put_IsVisible (w != SIZE_MINIMIZED); if (w != SIZE_MINIMIZED && told) lookIn (1200); return 0;
		case WM_MOVE: if (ctl) ctl->NotifyParentWindowPositionChanged (); return 0;
		case WM_SETFOCUS: if (ctl) ctl->MoveFocus (COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC); return 0;
		case WM_GETMINMAXINFO: { const int d = (int)GetDpiForWindow (h); ((MINMAXINFO*)l)->ptMinTrackSize = {MulDiv (980, d, 96), MulDiv (660, d, 96)}; return 0; }
		case WM_DPICHANGED: { const RECT* r = (const RECT*)l; SetWindowPos (h, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE); return 0; }
		case WM_TIMER:
			if (w == LOOK) { KillTimer (h, LOOK); check (); return 0; }
			if (w == 2)
			{
				KillTimer (h, 2); const int me = shot; if (steps[(size_t)me].seen) steps[(size_t)me].seen ();
				view->ExecuteScript (L"window.nabbedSay ? nabbedSay () : ''", Callback<ICoreWebView2ExecuteScriptCompletedHandler> ([me] (HRESULT, LPCWSTR t) -> HRESULT { const auto s = utf8 (t ? t : L""); writeFile (shots / (L"web" + std::to_wstring (me) + L".txt"), {s.begin (), s.end ()}); return S_OK; }).Get ()); ComPtr<IStream> s; SHCreateStreamOnFileEx ((shots / (L"web" + std::to_wstring (shot) + L".png")).c_str (), STGM_CREATE | STGM_WRITE, FILE_ATTRIBUTE_NORMAL, TRUE, nullptr, &s);
				view->CapturePreview (COREWEBVIEW2_CAPTURE_PREVIEW_IMAGE_FORMAT_PNG, s.Get (), Callback<ICoreWebView2CapturePreviewCompletedHandler> ([s] (HRESULT) -> HRESULT { s->Commit (STGC_DEFAULT); shot++; nextShot (); return S_OK; }).Get ());
			}
			return 0;
		case WM_APP + 1: if (w == COREWEBVIEW2_PROCESS_FAILED_KIND_BROWSER_PROCESS_EXITED) { if (ctl) ctl->Close (); view.Reset (); ctl.Reset (); env.Reset (); make (); } else { if (view) view->Reload (); } lookIn (4000); return 0;
		case WM_ACTIVATE: if (LOWORD (w) != WA_INACTIVE && told) lookIn (1200); return DefWindowProcW (h, m, w, l);
		case WM_CLOSE: if (!IsIconic (h) && !IsZoomed (h)) GetWindowRect (h, &place); DestroyWindow (h); return 0;
		case WM_DESTROY: win = nullptr; if (ctl) ctl->Close (); view.Reset (); ctl.Reset (); env.Reset (); host.heard ({{"t", "closed"}}); return 0;
		default: return DefWindowProcW (h, m, w, l);
	}
}
static void make () // the browser part, in the window that's there
{
	if (env) { env->CreateCoreWebView2Controller (win, Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler> ([] (HRESULT r, ICoreWebView2Controller* k) { return ready (r, k); }).Get ()); return; } auto o = Microsoft::WRL::Make<CoreWebView2EnvironmentOptions> (); if (soft) o->put_AdditionalBrowserArguments (L"--disable-gpu");
	const HRESULT hr = CreateCoreWebView2EnvironmentWithOptions (nullptr, (soft ? host.cache / L"Plain" : host.cache).c_str (), o.Get (), Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler> ([] (HRESULT got, ICoreWebView2Environment* e) -> HRESULT {
		if (!win) return S_OK;
		if (FAILED (got) || !e) { fail (L"The window couldn't be drawn.", got); return S_OK; }
		env = e; return e->CreateCoreWebView2Controller (win, Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler> ([] (HRESULT r, ICoreWebView2Controller* k) { return ready (r, k); }).Get ());
	}).Get ());
	if (FAILED (hr)) fail (L"WebView2 isn't on this PC.", hr);
}
void open (Host o, const std::wstring& p)
{
	page = p;
	if (win) { if (IsIconic (win)) ShowWindow (win, SW_RESTORE); ShowWindow (win, SW_SHOW); SetForegroundWindow (win); send ({{"t", "page"}, {"page", utf8 (p)}}); return; }
	host = std::move (o); const HINSTANCE me = GetModuleHandleW (nullptr);
	static const ATOM once = [me] { WNDCLASSEXW c {}; c.cbSize = sizeof c; c.lpfnWndProc = proc; c.hInstance = me; c.lpszClassName = L"NabbedPages"; c.hCursor = LoadCursorW (nullptr, IDC_ARROW); c.hbrBackground = CreateSolidBrush (RGB (28, 28, 27)); c.hIcon = LoadIconW (me, MAKEINTRESOURCEW (1)); return RegisterClassExW (&c); } ();
	if (!once) return;
	win = CreateWindowExW (0, L"NabbedPages", L"Nabbed", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, CW_USEDEFAULT, CW_USEDEFAULT, 1440, 900, nullptr, nullptr, me, nullptr); if (!win) return;
	const BOOL dark = TRUE; DwmSetWindowAttribute (win, 20, &dark, sizeof dark);
	if (place.right > place.left && MonitorFromRect (&place, MONITOR_DEFAULTTONULL)) SetWindowPos (win, nullptr, place.left, place.top, place.right - place.left, place.bottom - place.top, SWP_NOZORDER);
	else { const int d = (int)GetDpiForWindow (win); MONITORINFO i {}; i.cbSize = sizeof i; GetMonitorInfoW (MonitorFromWindow (win, MONITOR_DEFAULTTONEAREST), &i); const Box b = Box::of (i.rcWork); const int w = std::min (MulDiv (1440, d, 96), b.w - 40), h = std::min (MulDiv (900, d, 96), b.h - 40); SetWindowPos (win, nullptr, b.x + (b.w - w) / 2, b.y + (b.h - h) / 2, w, h, SWP_NOZORDER); }
	ShowWindow (win, SW_SHOWNORMAL); SetForegroundWindow (win);
	cures = 0; told = false; make ();
}
void dark () { if (ctl) ctl->put_IsVisible (FALSE); lookIn (400); }
void send (const json& j) { if (view) view->PostWebMessageAsJson (wide (j.dump (-1, ' ', false, json::error_handler_t::replace)).c_str ()); }
bool isOpen () { return win != nullptr; }
HWND window () { return win; }
void hide (bool h) { if (win) ShowWindow (win, h ? SW_HIDE : SW_SHOW); }
void close () { if (win) DestroyWindow (win); }
void pictures (const fs::path& f, std::vector<Step> v, std::function<void (int)> d) { shots = f; steps = std::move (v); shotsDone = std::move (d); shot = 0; }
} // namespace nabbed::web
#endif
