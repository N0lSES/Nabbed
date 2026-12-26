#include "capture.h"
#include "encode.h"
#include <dwmapi.h>
#include <mfapi.h>
#include <mfreadwrite.h>
#include <cwctype>
#include <map>
#include <set>

namespace nabbed
{
static std::wstring lower (std::wstring s) { for (auto& c : s) c = (wchar_t)towlower (c); return s; }

class Copied final : public Grab // point by point: slower, for where Windows can't do it the other way
{
public:
	Copied (ID3D11Device* d, HWND a, HMONITOR b) : win (a), mon (b) { how = L"copied"; d->AddRef (); dev.p = d; d->GetImmediateContext (ctx.put ()); screen = GetDC (nullptr); mem = CreateCompatibleDC (screen); }
	~Copied () { if (dib) { SelectObject (mem, was); DeleteObject (dib); } DeleteDC (mem); ReleaseDC (nullptr, screen); }
	bool look () override
	{
		RECT r {}; if (win) { if (!IsWindow (win)) { over = true; return false; } POINT p {}; if (IsIconic (win) || !GetClientRect (win, &r) || !ClientToScreen (win, &p)) return false; OffsetRect (&r, p.x, p.y); }
		else { MONITORINFO i {}; i.cbSize = sizeof i; if (!GetMonitorInfoW (mon, &i)) { over = true; return false; } r = i.rcMonitor; }
		const int a = r.right - r.left, b = r.bottom - r.top; if (a < 8 || b < 8) return false;
		if (a != w || b != h)
		{
			if (dib) { SelectObject (mem, was); DeleteObject (dib); } BITMAPINFO q {}; q.bmiHeader = {sizeof (BITMAPINFOHEADER), a, -b, 1, 32, BI_RGB}; dib = CreateDIBSection (mem, &q, DIB_RGB_COLORS, (void**)&bits, nullptr, 0); if (!dib) return false; was = SelectObject (mem, dib); w = a; h = b;
			D3D11_TEXTURE2D_DESC d {}; d.Width = (UINT)w; d.Height = (UINT)h; d.MipLevels = d.ArraySize = 1; d.Format = DXGI_FORMAT_B8G8R8A8_UNORM; d.SampleDesc.Count = 1; d.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET; if (FAILED (dev->CreateTexture2D (&d, nullptr, tex.put ()))) return false; tex->SetEvictionPriority (DXGI_RESOURCE_PRIORITY_MAXIMUM);
		}
		BitBlt (mem, 0, 0, w, h, screen, r.left, r.top, SRCCOPY); GdiFlush (); ctx->UpdateSubresource (tex.p, 0, nullptr, bits, (UINT)w * 4, 0); came++; return true;
	}
private:
	HWND win; HMONITOR mon; Com<ID3D11Device> dev; Com<ID3D11DeviceContext> ctx; HDC screen, mem; HBITMAP dib = nullptr; HGDIOBJ was = nullptr; uint32_t* bits = nullptr;
};
#ifdef NO_WEB
std::unique_ptr<Grab> winGrab (ID3D11Device*, HWND, HMONITOR, bool) { return nullptr; }
Playing playing () { return {}; }
#endif
std::unique_ptr<Grab> copyGrab (ID3D11Device* d, HWND h, HMONITOR m) { return std::make_unique<Copied> (d, h, m); }

int hzOf (HMONITOR m)
{
	MONITORINFOEXW i {}; i.cbSize = sizeof i; DEVMODEW q {}; q.dmSize = sizeof q; return m && GetMonitorInfoW (m, &i) && EnumDisplaySettingsW (i.szDevice, ENUM_CURRENT_SETTINGS, &q) && q.dmDisplayFrequency > 1 ? (int)q.dmDisplayFrequency : 60;
}
std::vector<Screen> screens ()
{
	std::vector<Screen> v; EnumDisplayMonitors (nullptr, nullptr, [] (HMONITOR h, HDC, LPRECT r, LPARAM p) -> BOOL { MONITORINFOEXW i {}; i.cbSize = sizeof i; GetMonitorInfoW (h, &i); ((std::vector<Screen>*)p)->push_back ({i.szDevice, L"", Box::of (*r), h, (i.dwFlags & MONITORINFOF_PRIMARY) != 0}); return TRUE; }, (LPARAM)&v);
	std::sort (v.begin (), v.end (), [] (const Screen& a, const Screen& b) { return a.main != b.main ? a.main : a.box.x < b.box.x; }); int n = 0; for (auto& s : v) s.name = L"Screen " + std::to_wstring (++n) + (s.main ? L", your main one" : L""), s.hz = hzOf (s.h); return v;
}
static std::wstring pathOf (DWORD id) { const HANDLE p = OpenProcess (PROCESS_QUERY_LIMITED_INFORMATION, FALSE, id); if (!p) return {}; wchar_t f[1024]; DWORD n = 1024; const bool ok = QueryFullProcessImageNameW (p, 0, f, &n); CloseHandle (p); return ok ? std::wstring (f, n) : L""; }
static std::wstring readName (const std::wstring& f)
{
	DWORD no = 0; const DWORD size = GetFileVersionInfoSizeW (f.c_str (), &no); if (!size) return {}; std::vector<char> d (size); struct Lang { WORD l, c; }* lang = nullptr; UINT k = 0;
	if (GetFileVersionInfoW (f.c_str (), 0, size, d.data ()) && VerQueryValueW (d.data (), L"\\VarFileInfo\\Translation", (void**)&lang, &k) && k >= sizeof (Lang)) { wchar_t q[64]; swprintf (q, 64, L"\\StringFileInfo\\%04x%04x\\FileDescription", lang->l, lang->c); wchar_t* s = nullptr; if (VerQueryValueW (d.data (), q, (void**)&s, &k) && k > 1 && s && *s && wcslen (s) < 48) return s; } return {};
}
static std::wstring described (const std::wstring& f) // what a program calls itself. Read once: it's slow, and this is asked twice a second
{
	static std::mutex lock; static std::map<std::wstring, std::wstring> known; { std::lock_guard l (lock); if (const auto i = known.find (f); i != known.end ()) return i->second; } auto n = readName (f); std::lock_guard l (lock); return known[f] = std::move (n);
}
Window windowOf (HWND h)
{
	Window w; w.h = h; GetWindowThreadProcessId (h, &w.pid); wchar_t t[512] = L""; GetWindowTextW (h, t, 512); w.title = t; w.path = pathOf (w.pid); w.name = described (w.path); if (w.name.empty ()) w.name = fs::path (w.path).stem ().wstring (); return w;
}
std::vector<Window> windows ()
{
	std::vector<Window> v; EnumWindows ([] (HWND h, LPARAM p) -> BOOL
	{
		DWORD hidden = 0, id = 0; if (!IsWindowVisible (h) || GetWindow (h, GW_OWNER) || (GetWindowLongPtrW (h, GWL_EXSTYLE) & WS_EX_TOOLWINDOW)) return TRUE; if (SUCCEEDED (DwmGetWindowAttribute (h, DWMWA_CLOAKED, &hidden, sizeof hidden)) && hidden) return TRUE; GetWindowThreadProcessId (h, &id); if (id == GetCurrentProcessId ()) return TRUE;
		wchar_t c[128] = L""; GetClassNameW (h, c, 128); if (!wcscmp (c, L"Progman") || !wcscmp (c, L"WorkerW")) return TRUE; Window w = windowOf (h); if (!w.title.empty ()) ((std::vector<Window>*)p)->push_back (std::move (w)); return TRUE;
	}, (LPARAM)&v); return v;
}

// ---------- Games ----------
static const wchar_t* const PLACES[] = {L"\\steamapps\\common\\", L"\\epic games\\", L"\\gog galaxy\\games\\", L"\\gog games\\", L"\\xboxgames\\", L"\\riot games\\", L"\\ea games\\", L"\\origin games\\", L"\\ubisoft game launcher\\games\\", L"\\battle.net\\games\\", L"\\itch\\apps\\"};
static const std::set<std::wstring>& notGames () // full screen, but no
{
	static const std::set<std::wstring> s {L"explorer", L"chrome", L"msedge", L"firefox", L"brave", L"opera", L"vivaldi", L"vlc", L"mpv", L"mpc-hc64", L"nabbit", L"nabbshot", L"nabbed", L"noodle", L"spotify", L"discord", L"obs64", L"steam", L"steamwebhelper", L"epicgameslauncher", L"galaxyclient", L"powerpnt", L"code", L"devenv", L"applicationframehost", L"searchhost", L"startmenuexperiencehost", L"shellexperiencehost", L"lockapp", L"logonui", L"video.ui", L"microsoft.media.player", L"photos", L"mstsc", L"vmware", L"virtualboxvm", L"unitycrashhandler64", L"crashreportclient", L"wallpaper64", L"wallpaper32", L"textinputhost", L"riotclientservices", L"riotclientux", L"leagueclientux", L"eadesktop", L"upc", L"battle.net", L"launcher"}; return s;
}
static std::wstring stem (const std::wstring& p) { return lower (fs::path (p).stem ().wstring ()); }
bool looksLikeGame (const std::wstring& path) { const auto p = lower (path); if (notGames ().count (stem (p))) return false; for (const auto* s : PLACES) if (p.find (s) != std::wstring::npos) return p.find (L"\\epic games\\launcher\\") == std::wstring::npos && p.find (L"\\wallpaper_engine\\") == std::wstring::npos; return false; }
std::wstring gameName (const std::wstring& path, const std::wstring& title, const std::wstring& said)
{
	const auto p = lower (path); for (const auto* s : PLACES) if (const auto i = p.find (s); i != std::wstring::npos) { const size_t a = i + wcslen (s), b = path.find (L'\\', a); if (b != std::wstring::npos && b > a) return path.substr (a, b - a); } // (stores name the folder after the game)
	if (!title.empty () && title.size () < 40) return title; return !said.empty () ? said : !path.empty () ? fs::path (path).stem ().wstring () : L"Game";
}
bool fillsScreen (HWND h) { RECT r; MONITORINFO i {}; i.cbSize = sizeof i; if (!GetWindowRect (h, &r) || !GetMonitorInfoW (MonitorFromWindow (h, MONITOR_DEFAULTTONEAREST), &i)) return false; const LONG_PTR st = GetWindowLongPtrW (h, GWL_STYLE); return (st & WS_CAPTION) != WS_CAPTION && r.left <= i.rcMonitor.left && r.top <= i.rcMonitor.top && r.right >= i.rcMonitor.right && r.bottom >= i.rcMonitor.bottom; }
Game findGame (const Game& now, const std::vector<std::wstring>& also)
{
	const auto count = [&] (HWND h) -> Game
	{
		DWORD id = 0; if (!h || !IsWindowVisible (h)) return {}; GetWindowThreadProcessId (h, &id); if (!id || id == GetCurrentProcessId ()) return {}; const auto path = pathOf (id); if (path.empty ()) return {}; const auto p = lower (path); const bool told = std::any_of (also.begin (), also.end (), [&] (const std::wstring& a) { return lower (a) == p; }); RECT r {}; GetClientRect (h, &r); if (r.right < 320 || r.bottom < 240) { if (!IsIconic (h)) return {}; }
		if (!told && !looksLikeGame (path) && (notGames ().count (stem (p)) || !fillsScreen (h) || p.find (L"\\windows\\") != std::wstring::npos)) return {}; wchar_t t[256] = L"", c[64] = L""; GetClassNameW (h, c, 64); if (!wcscmp (c, L"Progman") || !wcscmp (c, L"WorkerW")) return {}; GetWindowTextW (h, t, 256); return {h, id, path, gameName (path, t, described (path))};
	};
	const HWND front = GetForegroundWindow (); if (now && front == now.h && IsWindow (now.h)) return now; if (auto g = count (front)) return g; if (now && IsWindow (now.h) && IsWindowVisible (now.h)) return now;
	for (const auto& w : windows ()) if (std::any_of (also.begin (), also.end (), [&] (const std::wstring& a) { return lower (a) == lower (w.path); }) || looksLikeGame (w.path)) if (auto g = count (w.h)) return g; return {};
}

// ---------- Cameras ----------
static std::vector<Com<IMFActivate>> cameras () { std::vector<Com<IMFActivate>> v; Com<IMFAttributes> a; IMFActivate** l = nullptr; UINT32 n = 0; if (!startMedia () || FAILED (MFCreateAttributes (a.put (), 1)) || FAILED (a->SetGUID (MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE, MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_GUID)) || FAILED (MFEnumDeviceSources (a.p, &l, &n))) return v; for (UINT32 i = 0; i < n; i++) { Com<IMFActivate> c; c.p = l[i]; v.push_back (std::move (c)); } CoTaskMemFree (l); return v; }
static std::wstring word (IMFActivate* a, const GUID& g) { WCHAR* s = nullptr; UINT32 n = 0; std::wstring r; if (SUCCEEDED (a->GetAllocatedString (g, &s, &n))) { r = s; CoTaskMemFree (s); } return r; }
std::vector<Camera::Which> Camera::all () { std::vector<Which> v; for (const auto& c : cameras ()) v.push_back ({word (c.p, MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_SYMBOLIC_LINK), word (c.p, MF_DEVSOURCE_ATTRIBUTE_FRIENDLY_NAME)}); return v; }
Camera::~Camera () { quit = true; thread.join (); }
bool Camera::look (Image& i) { std::lock_guard l (lock); if (!fresh) return false; std::swap (i, now); fresh = false; return true; }
Camera::Camera (std::wstring n) : id (std::move (n))
{
	thread = std::thread ([this]
	{
		CoInitializeEx (nullptr, COINIT_MULTITHREADED);
		{
			Com<IMFMediaSource> s; Com<IMFSourceReader> r; for (const auto& c : cameras ()) if (id.empty () || word (c.p, MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_SYMBOLIC_LINK) == id) { c->ActivateObject (__uuidof (IMFMediaSource), s.out ()); break; }
			Com<IMFAttributes> a; MFCreateAttributes (a.put (), 1); a->SetUINT32 (MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, TRUE); const DWORD first = (DWORD)MF_SOURCE_READER_FIRST_VIDEO_STREAM; UINT32 w = 0, h = 0; LONG stride = 0;
			if (s && SUCCEEDED (MFCreateSourceReaderFromMediaSource (s.p, a.p, r.put ())))
			{
				Com<IMFMediaType> best, t; double most = -1; for (DWORD i = 0; SUCCEEDED (r->GetNativeMediaType (first, i, t.put ())); i++) { UINT32 x = 0, y = 0, p = 0, q = 1; MFGetAttributeSize (t.p, MF_MT_FRAME_SIZE, &x, &y); MFGetAttributeRatio (t.p, MF_MT_FRAME_RATE, &p, &q); const double fps = q ? (double)p / q : 0, worth = (y <= 1080 ? y : 200) + (fps >= 29 ? 2000 : 0) + std::min (fps, 60.0); if (worth > most) { most = worth; best = t; } } // (up to 1080, and smooth before sharp)
				if (best) r->SetCurrentMediaType (first, nullptr, best.p); Com<IMFMediaType> o; MFCreateMediaType (o.put ()); o->SetGUID (MF_MT_MAJOR_TYPE, MFMediaType_Video); o->SetGUID (MF_MT_SUBTYPE, MFVideoFormat_RGB32);
				if (FAILED (r->SetCurrentMediaType (first, nullptr, o.p)) || FAILED (r->GetCurrentMediaType (first, t.put ()))) r = {}; else { MFGetAttributeSize (t.p, MF_MT_FRAME_SIZE, &w, &h); UINT32 z = 0; stride = SUCCEEDED (t->GetUINT32 (MF_MT_DEFAULT_STRIDE, &z)) ? (LONG)(INT32)z : (LONG)w * 4; }
			}
			while (r && !quit)
			{
				DWORD fl = 0; LONGLONG at = 0; Com<IMFSample> q; if (FAILED (r->ReadSample (first, 0, nullptr, &fl, &at, q.put ())) || (fl & (MF_SOURCE_READERF_ERROR | MF_SOURCE_READERF_ENDOFSTREAM))) break; Com<IMFMediaBuffer> b; BYTE* d = nullptr; DWORD k = 0; if (!q || FAILED (q->ConvertToContiguousBuffer (b.put ())) || FAILED (b->Lock (&d, nullptr, &k))) continue;
				const size_t row = (size_t)std::abs (stride); if (k >= row * h && w && h) { Image i ((int)w, (int)h); for (UINT32 y = 0; y < h; y++) { const auto* p = (const uint32_t*)(d + row * (stride < 0 ? h - 1 - y : y)); for (UINT32 x = 0; x < w; x++) i.at ((int)x, (int)y) = p[x] | 0xFF000000u; } std::lock_guard l (lock); now = std::move (i); fresh = true; } b->Unlock ();
			}
			r = {}; if (s) s->Shutdown ();
		}
		gone = true; CoUninitialize ();
	});
}
} // namespace nabbed
