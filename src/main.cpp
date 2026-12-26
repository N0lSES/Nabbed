// Nabbed: sits by the clock, holds on to the last while of whatever you're playing, and records. Everything stays on this computer.
#include "clip.h"
#include "ingame.h"
#include "nabbit.h"
#include "store.h"
#include "web.h"
#include <fstream>
#include <commctrl.h>
#include <shellapi.h>
#include <shlobj.h>
#include <windowsx.h>
#include <array>

using namespace nabbed;
enum : UINT { TRAY = WM_APP + 11, REAP, KEPT, OPEN, MADE, SPLIT, GAMED };
enum : UINT_PTR { BIN = 1, BEAT, TEMP, PART, TWICE };
static constexpr double MOST = 10; // MB a friend can get
static constexpr int64_t HALF_HOUR = 1800;

static fs::path special (REFKNOWNFOLDERID id) { PWSTR p = nullptr; fs::path r; if (SUCCEEDED (SHGetKnownFolderPath (id, 0, nullptr, &p))) r = p; CoTaskMemFree (p); return r; }
static std::string escaped (const std::string& s) { std::string r; for (const unsigned char c : s) { char t[4]; if (isalnum (c) || strchr ("-_.~", c)) r += (char)c; else { snprintf (t, 4, "%%%02X", c); r += t; } } return r; }
static std::wstring clockOf (double t) { const int n = (int)t; wchar_t s[32]; if (n >= 3600) swprintf (s, 32, L"%d:%02d:%02d", n / 3600, n / 60 % 60, n % 60); else swprintf (s, 32, L"%d:%02d", n / 60, n % 60); return s; }
static std::wstring lengthOf (int s) { return s < 60 ? std::to_wstring (s) + L" seconds" : s == 60 ? L"minute" : std::to_wstring (s / 60) + L" minutes"; }

static Image smaller (const Image& i) { const int z = (i.w + 959) / 960; if (z < 2) return i; Image s (i.w / z, i.h / z); for (int y = 0; y < s.h; y++) for (int x = 0; x < s.w; x++) { uint32_t c[3] {}; for (int b = 0; b < z; b++) for (int a = 0; a < z; a++) { const uint32_t p = i.at (x * z + a, y * z + b); for (int k = 0; k < 3; k++) c[k] += p >> (8 * k) & 255; } const auto n = (uint32_t)(z * z); s.at (x, y) = 0xFF000000u | c[2] / n << 16 | c[1] / n << 8 | c[0] / n; } return s; }

class App
{
public:
	App (HINSTANCE me, fs::path data, fs::path films, fs::path cachePath, fs::path shotsPath, bool test) : store (std::move (data), std::move (films)), testing (test), cache (std::move (cachePath)), shots (std::move (shotsPath))
	{
		WNDCLASSEXW c {}; c.cbSize = sizeof c; c.lpfnWndProc = proc; c.hInstance = me; c.lpszClassName = L"NabbitNabbed"; RegisterClassExW (&c); hwnd = CreateWindowExW (0, c.lpszClassName, L"Nabbed", 0, 0, 0, 0, 0, nullptr, nullptr, me, this); /* never shown */ if (!store.set.welcomed && !testing) store.set.hold = false; // (not before it's been asked about)
		c.lpfnWndProc = viewProc; c.lpszClassName = L"NabbedView"; c.hCursor = LoadCursorW (nullptr, IDC_ARROW); c.hbrBackground = (HBRUSH)GetStockObject (BLACK_BRUSH); RegisterClassExW (&c);
		engine = std::make_unique<Engine> (Engine::Out {[this] (Kept k) { auto* p = new Kept (std::move (k)); if (!PostMessageW (hwnd, KEPT, 0, (LPARAM)p)) delete p; }, [this] (const std::wstring& g) { return wholePlace (g); }, nullptr, [this] { PostMessageW (hwnd, GAMED, 0, 0); }, [this] (const std::wstring& t) { log (t); }}); apply ();
	}
	~App () { job.reset (); split.reset (); empty (); engine.reset (); }
	HWND hwnd = nullptr; Store store; std::unique_ptr<Engine> engine; const bool testing;

	void start (bool quiet) { listen (true); tray (NIM_ADD); store.look (); store.expire (Store::clock ()); tidy (); SetTimer (hwnd, TEMP, 20000, nullptr); if (!store.set.welcomed) { welcome (); quiet = false; } startWithWindows (); SetTimer (hwnd, BEAT, 90, nullptr); if (!quiet) pages (L"main"); }
	void pages (const wchar_t* p)
	{
		web::Host h; h.cache = cache; std::error_code no; fs::create_directories (store.folder (), no); fs::create_directories (cache / L"Sounds", no); h.folders = {{L"clips.nabbit", store.folder ()}, {L"sounds.nabbit", cache / L"Sounds"}}; h.heard = [this] (const json& j) { heard (j); }; h.picture = [this] (const std::string& id, std::wstring& type) { type = L"image/jpeg"; return store.find (id) ? readFile (look (id)) : std::vector<uint8_t> (); }; h.log = [this] (const std::wstring& t) { log (t); }; h.sized = [this] (bool on) { if (!on && view) ShowWindow (view, SW_HIDE); };
		web::open (h, p); SetTimer (hwnd, BEAT, 90, nullptr);
	}
	void thumb (const std::string& id, const Image& i) const { if (i) writeFile (look (id), encode (i, Kind::jpg)); }
	void sample () { showMenu (false); note (L"Nabbed", L"The last 30 seconds, saved.", engine->shot (640)); } // (the build's own check)

private:
	fs::path cache, shots; NOTIFYICONDATAW icon {}; UINT taskbar = RegisterWindowMessageW (L"TaskbarCreated"); bool failed[ACTIONS] {}, hearing = false; std::vector<std::unique_ptr<Surface>> windows_; Note* told = nullptr; Dot* dot = nullptr; Menu* menu = nullptr; std::vector<std::string> bin; std::string chosen, opened; Nabbit nabbit; DWORD nabbitAt = 0; int ticks_ = 0;
	fs::path look (const std::string& id) const { return cache / L"Looks" / (wide (id) + L".jpg"); }
	fs::path wholePlace (const std::wstring& g) const { return store.place (g, L" recording", true); }
	Scene& scene () { return store.set.scenes[(size_t)store.set.scene]; }
	void apply (bool fade = false) // what's changed, to the engine
	{
		auto& s = store.set; for (int i = 0; i < CHANNELS; i++) { auto& e = engine->sound (); e.loud[i] = s.loud[i]; e.mute[i] = s.mute[i]; e.leave[i] = i == MUSIC && s.leaveMusic; } engine->sound ().mic (s.mic); engine->set (s.config ()); engine->scene (scene (), fade);
	}
	void changed (bool fade = false) { store.keep (); apply (fade); state (); }

	// ---------- Shortcuts and the clock ----------
	void listen (bool on) { for (int i = 0; i < ACTIONS; i++) { UnregisterHotKey (hwnd, i + 1); const Keys k = store.set.keys[i]; failed[i] = on && !testing && k.vk && !RegisterHotKey (hwnd, i + 1, k.mod | MOD_NOREPEAT, k.vk); } }
	void tray (DWORD what)
	{
		if (testing) return; icon.cbSize = sizeof icon; icon.hWnd = hwnd; icon.uID = 1; icon.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP | NIF_SHOWTIP; icon.uCallbackMessage = TRAY; if (!icon.hIcon) icon.hIcon = (HICON)LoadImageW (GetModuleHandleW (nullptr), MAKEINTRESOURCEW (1), IMAGE_ICON, GetSystemMetrics (SM_CXSMICON), GetSystemMetrics (SM_CYSMICON), 0); wcscpy (icon.szTip, L"Nabbed"); Shell_NotifyIconW (what, &icon);
	}
	void welcome ()
	{
		TASKDIALOGCONFIG t {}; t.cbSize = sizeof t; t.hInstance = GetModuleHandleW (nullptr); t.dwFlags = TDF_USE_COMMAND_LINKS | TDF_VERIFICATION_FLAG_CHECKED | TDF_ALLOW_DIALOG_CANCELLATION; t.pszWindowTitle = L"Nabbed"; t.pszMainIcon = MAKEINTRESOURCEW (1); t.pszMainInstruction = L"Hold on to the last 30 seconds, all the time?"; t.pszContent = L"Nabbed sits by the clock. When something good happens, press Alt + F9 and it's saved. Press it twice for the last 2 minutes. Your microphone is part of it: mute it in the window if you'd rather it wasn't. Everything stays on this computer.";
		const TASKDIALOG_BUTTON b[] = {{101, L"Yes, whatever I'm doing\nNothing's written to the disk until you save."}, {103, L"Yes, but only while a game is open\nFor a computer that has little to spare."}, {102, L"No, I'll press record myself\nYou can switch it on later."}}; t.pButtons = b; t.cButtons = 3; t.pszVerificationText = L"Start Nabbed with Windows"; int got = 0; BOOL ticked = TRUE; if (testing || FAILED (TaskDialogIndirect (&t, &got, nullptr, &ticked)) || (got < 101 || got > 103)) got = 0;
		store.set.hold = got == 101 || got == 103; if (got) { store.set.onlyGames = got == 103; store.set.startup = ticked != FALSE; store.set.welcomed = true; store.keep (); } else store.set.startup = false; apply (); // (closed without answering: asked again next time, and nothing's held until then)
	}
	void startWithWindows () const
	{
		if (testing) return; const wchar_t* const key = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run"; if (!store.set.startup) { RegDeleteKeyValueW (HKEY_CURRENT_USER, key, L"Nabbed"); return; } wchar_t me[2048]; GetModuleFileNameW (nullptr, me, 2048); const std::wstring v = L"\"" + std::wstring (me) + L"\" --quiet"; RegSetKeyValueW (HKEY_CURRENT_USER, key, L"Nabbed", REG_SZ, v.c_str (), (DWORD)((v.size () + 1) * 2));
	}
	template <class T> T* own (std::unique_ptr<T> w) { T* p = w.get (); windows_.push_back (std::move (w)); return p; }
	void note (const std::wstring& h, const std::wstring& t, Image i = {}) { if (!store.set.tell) return; if (told && told->hwnd) told->close (); told = own (std::make_unique<Note> (h, t, std::move (i))); if (!told->show (spotFor (engine->game ().h))) told = nullptr; PostMessageW (hwnd, REAP, 0, 0); }
	void showMenu (bool byClock)
	{
		if (menu) { menu->close (); return; } const auto k = [this] (int i) { return store.set.keys[i].vk ? keysName (store.set.keys[i]) : std::wstring (); }; std::vector<Menu::Row> r {{L"Save the last " + lengthOf (store.set.seconds), k (SAVE), [this] { act (SAVE); }}, {L"Save the last 2 minutes", store.set.keys[SAVE2].vk ? k (SAVE2) : store.set.twice && store.set.seconds < 120 && store.set.keys[SAVE].vk ? k (SAVE) + L", twice" : L"", [this] { act (SAVE2); }}, {engine->recording () ? L"Stop recording" : L"Start recording", k (RECORD), [this] { act (RECORD); }}, {L"Mark this moment", k (MARK), [this] { act (MARK); }}};
		if (byClock) { r.push_back ({L"Open Nabbed", L"", [this] { pages (L"main"); }}); r.push_back ({L"Your clips", L"", [this] { pages (L"clips"); }}); r.push_back ({L"Quit", L"", [this] { DestroyWindow (hwnd); }}); } else r.push_back ({L"Close", k (MENU), [] {}});
		auto m = std::make_unique<Menu> (r, byClock ? L"" : store.set.keys[MENU].vk ? k (MENU) + L" closes this" : L"Esc closes this", [this] { menu = nullptr; for (int i = 0; i < 4; i++) UnregisterHotKey (hwnd, 50 + i); PostMessageW (hwnd, REAP, 0, 0); }); menu = own (std::move (m)); if (!menu->show (spotFor (byClock ? nullptr : engine->game ().h), byClock)) { menu = nullptr; return; }
		if (!byClock && !testing) for (int i = 0; i < 4; i++) RegisterHotKey (hwnd, 50 + i, 0, (UINT)std::array {VK_UP, VK_DOWN, VK_RETURN, VK_ESCAPE}[(size_t)i]); // (the game keeps the keyboard, so these are borrowed while it's up)
	}
	double tapped = 0; // when the shortcut was pressed once, and may be pressed again
	void save (int n, double when = 0) { auto& s = store.set; if (!s.hold) { note (L"Nothing's held", L"The replay is off. Turn it on in Nabbed."); return; } if (!engine->save (n, store.place (engine->game ().name), when)) note (L"Nothing's held yet", engine->status ().on ? L"Give it a second." : L"It starts when a game does. You can change that in Settings."); }
	void tap () // once: the last while. Twice: the last 2 minutes
	{
		if (!store.set.twice || store.set.seconds >= 120) { save (store.set.seconds); return; } if (tapped > 0) { const double t = tapped; tapped = 0; KillTimer (hwnd, TWICE); save (120, t); } else { tapped = nabbed::now (); SetTimer (hwnd, TWICE, 400, nullptr); }
	}
	void log (const std::wstring& t) const // for finding out why something was slow. Only what the computer did, never what was on it
	{
		const fs::path f = store.data / L"log.txt"; std::error_code no; if (const auto n = fs::file_size (f, no); !no && n > 200000) { fs::remove (store.data / L"log-before.txt", no); fs::rename (f, store.data / L"log-before.txt", no); } FILE* o = _wfopen (f.c_str (), L"ab"); if (!o) return; SYSTEMTIME n; GetLocalTime (&n); fprintf (o, "%04d-%02d-%02d %02d:%02d:%02d  %s\r\n", n.wYear, n.wMonth, n.wDay, n.wHour, n.wMinute, n.wSecond, utf8 (t).c_str ()); fclose (o);
	}
	void act (int what)
	{
		auto& s = store.set; if (what == SAVE) save (s.seconds); else if (what == SAVE2) save (120);
		else if (what == RECORD) { if (engine->recording ()) engine->stop (); else if (engine->record (wholePlace (engine->game ().name))) note (L"Recording", s.keys[RECORD].vk ? keysName (s.keys[RECORD]) + L" stops it." : L"Stop it in Nabbed."); state (); }
		else if (what == MARK) { engine->mark (); note (L"Marked", L"You'll find it on the timeline."); }
		else if (what == MUTE) { s.mute[MIC] = !s.mute[MIC]; changed (); note (s.mute[MIC] ? L"Mic muted" : L"Mic on", s.mute[MIC] ? L"Clips won't have you in them." : L"Clips have you in them again."); }
		else if (what == PAUSE) { const auto st = engine->status (); if (st.recording) { engine->pause (!st.paused); note (st.paused ? L"Recording again" : L"Paused", st.paused ? L"" : L"Nothing's recorded until you go on."); } }
		else if (what == NEXT) { s.scene = (s.scene + 1) % (int)s.scenes.size (); chosen.clear (); engine->select (""); changed (true); note (L"Scene", wide (scene ().name)); }
		else if (what == MENU) showMenu (false);
	}
	void kept (Kept& k) // a clip or a recording is on the disk
	{
		if (k.file.empty () || (!k.ok && k.length < 0.5)) { note (k.whole ? L"It wasn't recorded" : L"It wasn't saved", k.problem.empty () ? L"Something went wrong." : k.problem); state (); return; } const std::wstring game = k.game.empty () ? L"Desktop" : k.game;
		Clip c; c.name = utf8 (game + (k.whole ? L", all of it" : L"")); c.game = utf8 (game); c.file = k.file.wstring (); c.length = k.length; c.w = k.w; c.h = k.h; c.whole = k.whole; c.marks = k.marks; c.sounds = k.sounds; store.add (c); const std::string id = store.all ()[0].id; if (!k.look) k.look = frameAt (k.file, std::min (1.0, k.length / 2)); thumb (id, smaller (k.look));
		if (store.set.sound && !testing) MessageBeep (MB_OK); note (k.whole ? L"Recording saved" : L"Nabbed", !k.problem.empty () ? k.problem : k.whole ? clockOf (k.length) + (k.marks.empty () ? L", all of it." : L", with the moments you marked.") : L"The last " + clockOf (k.length) + L", saved.", k.look); state ();
	}

	// ---------- The live picture in the window ----------
	HWND view = nullptr; int grab = 0; POINT from {}; Area was; Source wasCut; // grab: 1 moving it, or which corner
	void place (const json& j)
	{
		const auto n = [&] (const char* k) { const auto i = j.find (k); return i != j.end () && i->is_number () ? (int)std::lround (i->get<double> ()) : 0; }; const HWND in = web::window (); if (!in) return; if (!view) { view = CreateWindowExW (0, L"NabbedView", L"", WS_CHILD | WS_CLIPSIBLINGS, 0, 0, 8, 8, in, nullptr, GetModuleHandleW (nullptr), this); if (!view) return; }
		if (n ("w") < 8 || n ("h") < 8) { ShowWindow (view, SW_HIDE); engine->view (nullptr); return; } SetWindowPos (view, HWND_TOP, n ("x"), n ("y"), n ("w"), n ("h"), SWP_NOACTIVATE | SWP_SHOWWINDOW); engine->view (view);
	}
	Source* source (const std::string& id) { for (auto& s : scene ().has) if (s.id == id) return &s; return nullptr; }
	int cornerAt (const Area& a, double x, double y, double rx, double ry) const { const bool l = std::abs (x - std::clamp (a.x, 0.0, 1.0)) < rx, r = std::abs (x - std::clamp (a.x + a.w, 0.0, 1.0)) < rx, t = std::abs (y - std::clamp (a.y, 0.0, 1.0)) < ry, b = std::abs (y - std::clamp (a.y + a.h, 0.0, 1.0)) < ry; if (l && t) return 2; if (r && t) return 3; if (l && b) return 4; if (r && b) return 5; const bool across = y > a.y && y < a.y + a.h, down = x > a.x && x < a.x + a.w; return l && across ? 6 : r && across ? 7 : t && down ? 8 : b && down ? 9 : 0; }
	LRESULT onView (HWND h, UINT m, WPARAM w, LPARAM l)
	{
		RECT r {}; GetClientRect (h, &r); const double W = std::max (1L, r.right), H = std::max (1L, r.bottom), x = GET_X_LPARAM (l) / W, y = GET_Y_LPARAM (l) / H, near_ = 10.0 * GetDpiForWindow (h) / 96;
		if (m == WM_LBUTTONDOWN)
		{
			const auto at = engine->places (); grab = 0; const Source* const mine = source (chosen); if (const auto i = at.find (chosen); i != at.end () && mine && !mine->locked) { wasCut = *mine; grab = cornerAt (i->second, x, y, near_ / W, near_ / H); was = i->second; } if (!grab) { std::string hit; for (const auto& s : scene ().has) if (s.shown && !s.locked) if (const auto i = at.find (s.id); i != at.end () && i->second.in (x, y)) { hit = s.id; was = i->second; grab = 1; break; } if (hit != chosen) { chosen = hit; engine->select (chosen); state (); } }
			from = {GET_X_LPARAM (l), GET_Y_LPARAM (l)}; SetCapture (h); return 0;
		}
		if (m == WM_MOUSEMOVE && GetCapture () == h && grab) if (Source* s = source (chosen))
		{
			double dx = (GET_X_LPARAM (l) - from.x) / W, dy = (GET_Y_LPARAM (l) - from.y) / H; if (std::abs (GET_X_LPARAM (l) - from.x) + std::abs (GET_Y_LPARAM (l) - from.y) < 4 && grab == 1) return 0; Area a = was; const double sx = 8 / W, sy = 8 / H; const auto snap = [] (double v, double to, double by) { return std::abs (v - to) < by ? to : v; };
			if (grab == 1) { a.x += dx; a.y += dy; if (GetKeyState (VK_CONTROL) >= 0) { a.x = snap (a.x, 0, sx); a.x = snap (a.x + a.w, 1, sx) - a.w; a.x = snap (a.x + a.w / 2, 0.5, sx) - a.w / 2; a.y = snap (a.y, 0, sy); a.y = snap (a.y + a.h, 1, sy) - a.h; a.y = snap (a.y + a.h / 2, 0.5, sy) - a.h / 2; } a.x = std::clamp (a.x, 0.02 - a.w, 0.98); a.y = std::clamp (a.y, 0.02 - a.h, 0.98); }
			else if (grab > 5) // an edge: cuts some of it off, or makes words' box wider
			{
				const bool plain = s->kind == "words" || s->kind == "music"; const Source& c = wasCut; const double cw = 1 - c.left - c.right, ch = 1 - c.top - c.bottom; const auto side = [&] (double by, double len, double cut, double left) { return plain ? std::min (by, len - 0.03) : std::clamp (by, -cut / left * len, len * (1 - 0.05 / left)); }; // by: how far it goes in
				if (grab == 6) { const double d = side (dx, was.w, c.left, cw); a.x += d; a.w -= d; if (!plain) s->left = c.left + d / was.w * cw; } else if (grab == 7) { const double d = side (-dx, was.w, c.right, cw); a.w -= d; if (!plain) s->right = c.right + d / was.w * cw; } else if (grab == 8) { const double d = side (dy, was.h, c.top, ch); a.y += d; a.h -= d; if (!plain) s->top = c.top + d / was.h * ch; } else { const double d = side (-dy, was.h, c.bottom, ch); a.h -= d; if (!plain) s->bottom = c.bottom + d / was.h * ch; }
			}
			else { const bool left = grab == 2 || grab == 4, top = grab == 2 || grab == 3; const double nw = std::max (0.03, was.w + (left ? -dx : dx)), nh = std::max (0.03, was.h + (top ? -dy : dy)); double k = std::max (nw / was.w, nh / was.h); a.w = was.w * k; a.h = was.h * k; if (s->kind == "words" || s->kind == "music") { a.w = nw; a.h = nh; } if (left) a.x = was.x + was.w - a.w; if (top) a.y = was.y + was.h - a.h; } // (Ctrl: it doesn't cling to the edges)
			s->x = a.x; s->y = a.y; s->w = a.w; s->h = a.h; engine->scene (scene ()); return 0;
		}
		if (m == WM_LBUTTONUP) { if (GetCapture () == h) ReleaseCapture (); if (grab) store.keep (); grab = 0; return 0; }
		if (m == WM_SETCURSOR) { POINT p; GetCursorPos (&p); ScreenToClient (h, &p); int c = grab; const auto at = engine->places (); const Source* const it = source (chosen); if (!c && it && !it->locked) if (const auto i = at.find (chosen); i != at.end ()) { c = cornerAt (i->second, p.x / W, p.y / H, near_ / W, near_ / H); if (!c && i->second.in (p.x / W, p.y / H)) c = 1; } SetCursor (LoadCursorW (nullptr, c == 1 ? IDC_SIZEALL : c == 6 || c == 7 ? IDC_SIZEWE : c > 7 ? IDC_SIZENS : c == 2 || c == 5 ? IDC_SIZENWSE : c ? IDC_SIZENESW : IDC_ARROW)); return TRUE; }
		if (m == WM_NCDESTROY) { view = nullptr; engine->view (nullptr); } if (m == WM_ERASEBKGND) return 1; if (m == WM_PAINT) { ValidateRect (h, nullptr); return 0; } return DefWindowProcW (h, m, w, l);
	}

	// ---------- Clips ----------
	void empty () // what was thrown away goes to the Recycle Bin
	{
		KillTimer (hwnd, BIN); for (const auto& id : bin) if (const Clip* c = store.find (id)) { std::wstring f = store.at (*c).wstring (); f.push_back (0); SHFILEOPSTRUCTW o {}; o.hwnd = web::window (); o.wFunc = FO_DELETE; o.pFrom = f.c_str (); o.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_SILENT | FOF_WANTNUKEWARNING; if (!SHFileOperationW (&o) && !o.fAnyOperationsAborted) { std::error_code no; fs::remove (look (id), no); store.drop (id); } } bin.clear ();
	}
	void tidy () const { std::error_code no; for (fs::directory_iterator i (cache / L"Looks", no), end; !no && i != end; i.increment (no)) if (i->path ().extension () == L".jpg" && !store.find (utf8 (i->path ().stem ().wstring ()))) { std::error_code x; fs::remove (i->path (), x); } unsplit (); }
	void unsplit () const { std::error_code no; for (fs::directory_iterator i (cache / L"Sounds", no), end; !no && i != end; i.increment (no)) if (i->is_directory (no)) for (fs::directory_iterator k (i->path (), no), e2; !no && k != e2; k.increment (no)) if (k->path ().extension () == L".wav") { std::error_code x; fs::remove (k->path (), x); } }
	bool copyFile (const fs::path& f) const // as if it was copied in its folder
	{
		const std::wstring p = f.wstring () + std::wstring (2, L'\0'); const HGLOBAL g = GlobalAlloc (GMEM_MOVEABLE, sizeof (DROPFILES) + p.size () * 2); if (!g) return false; auto* d = (DROPFILES*)GlobalLock (g); *d = {}; d->pFiles = sizeof (DROPFILES); d->fWide = TRUE; memcpy (d + 1, p.data (), p.size () * 2); GlobalUnlock (g);
		for (int i = 0; i < 8; i++) { if (OpenClipboard (hwnd)) { EmptyClipboard (); const bool ok = SetClipboardData (CF_HDROP, g) != nullptr; CloseClipboard (); if (!ok) GlobalFree (g); return ok; } Sleep (30); } GlobalFree (g); return false;
	}
	void sorry (const std::string& t) const { web::send ({{"t", "sorry"}, {"text", t}}); }
	void toNabbit (const Clip& c, bool friend_)
	{
		const Nabbit n = Nabbit::find (); if (!n) { sorry ("Nabbit isn't on this PC."); return; } if (friend_ && !n.does ("friend")) { sorry ("Sending to friends needs a newer Nabbit. Update it, open it once, and try again."); return; } if (!n.ask (friend_ ? L"--nabbit-friend=send" : L"--nabbit-open=trim", store.at (c))) sorry ("Nabbit couldn't be opened.");
	}
	struct Job { Make make; Clip clip; std::string then; std::atomic<float> part {0}; std::atomic<bool> stop {false}; bool ok = false; std::wstring problem; Image look; std::thread thread; ~Job () { stop = true; if (thread.joinable ()) thread.join (); } }; std::unique_ptr<Job> job;
	void makeClip (const std::vector<Clip>& of, const json& j) // somewhere else, while the page shows how far it is
	{
		if (job || of.empty ()) return; job = std::make_unique<Job> (); Job& k = *job; const Clip& c = of[0]; const auto num = [&] (const char* n, double d) { const auto i = j.find (n); return i != j.end () && i->is_number () ? i->get<double> () : d; }; const std::string cut = j.value ("cut", json ()) == "tall" ? "tall" : j.value ("cut", json ()) == "square" ? "square" : "";
		k.then = "save"; for (const char* t : {"copy", "friend"}) if (j.value ("then", json ()) == t) k.then = t; Make& m = k.make; for (const auto& x : of) m.parts.push_back ({store.at (x), 0, 0}); m.parts[0].a = num ("a", 0); m.parts[0].b = num ("b", 0); m.most = std::clamp (num ("fit", 0), 0.0, 5000.0); m.cut = cut == "tall" ? Cut::tall : cut == "square" ? Cut::square : Cut::wide; m.centre = std::clamp (num ("centre", 0.5), 0.0, 1.0); if (const auto l = j.find ("loud"); l != j.end () && l->is_array ()) for (const auto& x : *l) if (x.is_number () && m.loud.size () < 8) m.loud.push_back (std::clamp (x.get<float> (), 0.f, 2.f));
		if (k.then == "friend" && (m.most <= 0 || m.most > MOST)) m.most = MOST; else if (of.size () == 1) { store.set.fit = (int)m.most; store.keep (); } const bool passing = k.then != "save"; Clip& n = k.clip; n.name = c.name; n.game = c.game; n.star = !passing && c.star; n.sounds = {"Everything"}; if (passing) n.until = Store::clock () + HALF_HOUR; fs::path to = store.place (wide (c.game), of.size () > 1 ? L" joined" : L" cut"); if (passing) to = store.folder () / Store::TEMP / to.filename (); m.to = to; n.file = to.wstring ();
		k.thread = std::thread ([&k, h = hwnd] { CoInitializeEx (nullptr, COINIT_MULTITHREADED); k.ok = make (k.make, k.part, k.stop, k.problem); if (k.ok) { const auto c = clipInfo (k.make.to); k.clip.w = c.w; k.clip.h = c.h; k.clip.length = c.length; k.look = smaller (frameAt (k.make.to, 0)); } CoUninitialize (); PostMessageW (h, MADE, 0, 0); }); SetTimer (hwnd, PART, 200, nullptr); web::send ({{"t", "making"}, {"part", 0}});
	}
	void made ()
	{
		KillTimer (hwnd, PART); if (!job) return; const auto k = std::move (job); if (k->thread.joinable ()) k->thread.join (); if (!k->ok) { web::send ({{"t", "made"}, {"ok", false}, {"text", utf8 (k->stop ? L"" : k->problem)}}); return; } std::error_code no; store.add (k->clip); const Clip c = store.all ()[0]; thumb (c.id, k->look); const bool copied = k->then == "copy" && copyFile (k->make.to); const double mb = (double)fs::file_size (k->make.to, no) / 1e6; wchar_t t[40]; swprintf (t, 40, mb < 10 ? L"%.1f MB" : L"%.0f MB", mb);
		web::send ({{"t", "made"}, {"ok", true}, {"id", c.id}, {"text", utf8 (k->then == "copy" ? copied ? std::wstring (L"Copied, ") + t + L". Paste it anywhere." : L"Another program is using the clipboard. Try again." : k->then == "friend" ? L"Pick who it's for in Nabbit." : std::wstring (L"Saved, ") + t)}}); state (); if (k->then == "friend") toNabbit (c, true);
	}
	struct Split { std::string id; std::atomic<bool> stop {false}; bool ok = false; std::thread thread; ~Split () { stop = true; if (thread.joinable ()) thread.join (); } }; std::unique_ptr<Split> split;
	json address (const Clip& c) const { std::string a = "https://clips.nabbit"; const fs::path f = store.at (c), r = f.lexically_relative (store.folder ()); if (r.empty () || *r.begin () == L"..") return nullptr; for (const auto& x : r) a += "/" + escaped (utf8 (x.wstring ())); return a; }
	void showClip ()
	{
		const Clip* c = store.find (opened); if (!c || !web::isOpen ()) return; if (!c->w || c->length <= 0) { Clip n = *c; const auto i = clipInfo (store.at (n)); n.w = i.w; n.h = i.h; n.length = i.length; if (n.sounds.empty ()) for (int k = 0; k < i.sounds; k++) n.sounds.push_back (k ? k <= CHANNELS && i.sounds == CHANNELS + 1 ? CHANNEL[k - 1] : "Sound " + std::to_string (k) : "Everything"); if (i) store.change (n); c = store.find (opened); } if (c->length <= 0) { sorry ("That file can't be played."); return; }
		web::send ({{"t", "clip"}, {"id", c->id}, {"url", address (*c)}, {"length", c->length}, {"w", c->w}, {"h", c->h}, {"name", c->name}, {"game", c->game}, {"at", c->at}, {"marks", c->marks}, {"sounds", c->sounds}, {"fit", store.set.fit}, {"size", c->size}});
		split.reset (); if (c->sounds.size () > 1 && c->length <= 600) { split = std::make_unique<Split> (); split->id = c->id; split->thread = std::thread ([s = split.get (), f = store.at (*c), to = cache / L"Sounds" / wide (c->id), h = hwnd] { CoInitializeEx (nullptr, COINIT_MULTITHREADED); s->ok = splitSound (f, to, s->stop); CoUninitialize (); PostMessageW (h, SPLIT, 0, 0); }); } // (each sound by itself, to hear what turning one down does)
	}
	void leave () { opened.clear (); split.reset (); unsplit (); }

	// ---------- What the pages are told, and what they ask for ----------
	static std::wstring shortPath (const fs::path& p) { std::wstring f = p.wstring (); const std::wstring me = special (FOLDERID_Profile).wstring (); if (!me.empty () && f.rfind (me + L"\\", 0) == 0) f = f.substr (me.size () + 1); return f; }
	void state ()
	{
		if (!web::isOpen ()) return; const auto& s = store.set; json k = json::array (), l = json::array (), sc = json::array (), m = json::array (); for (int i = 0; i < ACTIONS; i++) k.push_back ({{"text", utf8 (keysName (s.keys[i]))}, {"set", s.keys[i].vk != 0}, {"failed", failed[i]}}); for (const auto& x : s.scenes) sc.push_back (toJson (x)); for (int i = 0; i < CHANNELS; i++) m.push_back ({{"name", CHANNEL[i]}, {"loud", s.loud[i]}, {"mute", s.mute[i]}, {"track", s.track[i]}});
		for (const auto& c : store.all ()) if (std::find (bin.begin (), bin.end (), c.id) == bin.end ()) l.push_back ({{"id", c.id}, {"name", c.name}, {"game", c.game}, {"at", c.at}, {"length", c.length}, {"w", c.w}, {"h", c.h}, {"size", c.size}, {"star", c.star}, {"whole", c.whole}, {"until", c.until}, {"marks", c.marks.size ()}, {"sounds", c.sounds}, {"file", utf8 (fs::path (c.file).filename ().wstring ())}}); if (GetTickCount () - nabbitAt > 5000 || !nabbitAt) { nabbit = Nabbit::find (); nabbitAt = std::max (1ul, GetTickCount ()); }
		json mics = json::array ({{{"id", ""}, {"name", "The one Windows uses"}}}); if (!testing) for (const auto& x : Listener::mics ()) mics.push_back ({{"id", utf8 (x.id)}, {"name", utf8 (x.name)}}); const auto over = store.over (); int64_t much = 0; for (const auto& id : over) much += store.find (id)->size; const auto st = engine->status ();
		std::vector<int> rates; for (const auto& x : screens ()) rates.push_back (std::clamp (x.hz, 24, 240)); if (rates.empty ()) rates.push_back (60);
		web::send ({{"t", "state"}, {"version", NABBED_VERSION}, {"keys", k}, {"clips", l}, {"bin", bin.size ()}, {"scenes", sc}, {"scene", s.scene}, {"chosen", chosen}, {"sounds", m}, {"mics", mics}, {"apart", engine->sound ().apart ()}, {"folder", utf8 (shortPath (store.folder ()))}, {"over", {{"n", over.size ()}, {"size", much}}}, {"used", store.used ()}, {"bits", bitsFor (std::max (1, st.w), std::max (1, st.h), s.fps ? s.fps : rates[0], s.config ().quality)}, {"rates", rates}, {"nabbit", {{"here", (bool)nabbit}, {"friend", nabbit.does ("friend")}}},
			{"longer", s.longer ()}, {"set", {{"seconds", s.seconds}, {"twice", s.twice}, {"height", s.height}, {"fps", s.fps}, {"quality", s.quality}, {"room", s.room}, {"hold", s.hold}, {"onlyGames", s.onlyGames}, {"whole", s.whole}, {"startup", s.startup}, {"pointer", s.pointer}, {"leaveMusic", s.leaveMusic}, {"tell", s.tell}, {"sound", s.sound}, {"mic", utf8 (s.mic)}}}});
	}
	void beat ()
	{
		const auto s = engine->status (); if (s.recording != (dot != nullptr)) { if (dot) { dot->close (); dot = nullptr; PostMessageW (hwnd, REAP, 0, 0); } else if (store.set.tell && !testing) { dot = own (std::make_unique<Dot> ()); if (!dot->show (spotFor (engine->game ().h))) dot = nullptr; } } if (dot) dot->say (s.paused ? L"Paused" : clockOf (s.recorded));
		if (!web::isOpen () || IsIconic (web::window ())) return; json l = json::array (); for (int i = 0; i < CHANNELS; i++) l.push_back (std::round (engine->sound ().level (i) * 1000) / 1000);
		web::send ({{"t", "beat"}, {"levels", l}, {"on", s.on}, {"card", s.card}, {"recording", s.recording}, {"paused", s.paused}, {"recorded", s.recorded}, {"held", s.held}, {"fps", s.fps}, {"missed", s.missed}, {"all", s.all}, {"memory", s.memory}, {"game", utf8 (s.game)}, {"empty", s.empty}, {"problem", utf8 (s.problem)}, {"w", s.w}, {"h", s.h}});
	}
	void lists () const // what a source could be
	{
		json w = json::array (), s = json::array (), c = json::array (); if (!testing) for (const auto& x : windows ()) w.push_back ({{"target", utf8 (x.path + L"|" + x.title)}, {"path", utf8 (x.path)}, {"title", utf8 (x.title)}, {"name", utf8 (x.name)}}); for (const auto& x : screens ()) s.push_back ({{"target", utf8 (x.device)}, {"name", utf8 (x.name)}, {"size", std::to_string (x.box.w) + " x " + std::to_string (x.box.h)}}); if (!testing) for (const auto& x : Camera::all ()) c.push_back ({{"target", utf8 (x.id)}, {"name", utf8 (x.name)}}); web::send ({{"t", "lists"}, {"windows", w}, {"screens", s}, {"cameras", c}, {"game", utf8 (engine->game ().name)}});
	}
	fs::path choose (bool folder) const
	{
		Com<IFileOpenDialog> d; if (FAILED (CoCreateInstance (CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, __uuidof (IFileOpenDialog), d.out ()))) return {}; DWORD o = 0; d->GetOptions (&o); d->SetOptions (o | (folder ? FOS_PICKFOLDERS : FOS_FILEMUSTEXIST) | FOS_FORCEFILESYSTEM); const COMDLG_FILTERSPEC f[] = {{L"Pictures", L"*.png;*.jpg;*.jpeg;*.bmp;*.webp"}}; if (!folder) d->SetFileTypes (1, f); d->SetTitle (folder ? L"Where should your clips go?" : L"Which picture?"); Com<IShellItem> i; PWSTR p = nullptr; if (FAILED (d->Show (web::window ())) || FAILED (d->GetResult (i.put ())) || FAILED (i->GetDisplayName (SIGDN_FILESYSPATH, &p))) return {}; const fs::path r = p; CoTaskMemFree (p); return r;
	}
	void add (const std::string& kind, std::string target, std::string name)
	{
		if (scene ().has.size () >= 40) return; if (kind == "picture") { const auto p = choose (false); if (p.empty ()) return; target = utf8 (p.wstring ()); name = utf8 (p.stem ().wstring ()); } Source s; s.id = "s" + std::to_string (GetTickCount64 ()); s.kind = kind; s.target = target; s.name = name.substr (0, 200); if (kind == "camera") { s.x = 0.75; s.w = 0.23; s.y = 0.7; s.h = 0.28; } else if (kind == "picture") { s.x = s.y = 0.3; s.w = s.h = 0.4; } else if (kind == "words") { s.x = 0.25; s.w = 0.5; s.y = 0.05; s.h = 0.12; } else if (kind == "music") { s.x = 0.02; s.y = 0.03; s.w = 0.4; s.h = 0.09; }
		Scene one; if (!fromJson (toJson (Scene {"x", {s}}), one) || one.has.empty ()) return; auto& has = scene ().has; const bool big = kind == "game" || kind == "window" || kind == "screen"; has.insert (big ? has.end () : has.begin (), s); chosen = s.id; engine->select (chosen); changed (); // (big things go behind)
	}
	void heard (const json& j)
	{
		const auto word = [&] (const char* k) { const auto i = j.find (k); return i != j.end () && i->is_string () ? i->get<std::string> () : std::string (); }; const auto yes = [&] (const char* k) { const auto i = j.find (k); return i != j.end () && i->is_boolean () && i->get<bool> (); }; const auto num = [&] (const char* k, double d) { const auto i = j.find (k); return i != j.end () && i->is_number () ? i->get<double> () : d; };
		const std::string t = word ("t"), id = word ("id"); auto& s = store.set; const int n = (int)num ("i", -1); const bool aScene = n >= 0 && n < (int)s.scenes.size ();
		if (t == "closed") { engine->view (nullptr); if (hearing) { hearing = false; listen (true); } leave (); empty (); }
		else if (t == "hello") { store.look (); state (); showClip (); } else if (t == "view") place (j); else if (t == "lists") lists ();
		else if (t == "nab") act (SAVE); else if (t == "record") act (RECORD); else if (t == "hold") { s.hold = !s.hold; changed (); }
		else if (t == "shot") { const Image i = engine->shot (); const fs::path f = shots / (store.place (engine->game ().name).stem ().wstring () + L".png"); if (i && writeFile (f, encode (i, Kind::png))) sorry ("It's in Pictures, with your Nabbshots."); else sorry ("It couldn't be saved."); }
		else if (t == "scene") { if (aScene && n != s.scene) { s.scene = n; chosen.clear (); engine->select (""); changed (true); } }
		else if (t == "newscene") { if (s.scenes.size () < 50) { s.scenes.push_back ({"Scene " + std::to_string (s.scenes.size () + 1), {}}); s.scene = (int)s.scenes.size () - 1; chosen.clear (); changed (true); } }
		else if (t == "namescene") { const auto w = word ("name").substr (0, 60); if (aScene && w.find_first_not_of (' ') != std::string::npos) { s.scenes[(size_t)n].name = w; changed (); } }
		else if (t == "dropscene") { if (aScene && s.scenes.size () > 1) { s.scenes.erase (s.scenes.begin () + n); s.scene = std::clamp (s.scene > n ? s.scene - 1 : s.scene, 0, (int)s.scenes.size () - 1); chosen.clear (); changed (); } }
		else if (t == "movescene") { const int to = n + (yes ("up") ? -1 : 1); if (aScene && to >= 0 && to < (int)s.scenes.size ()) { std::swap (s.scenes[(size_t)n], s.scenes[(size_t)to]); if (s.scene == n) s.scene = to; else if (s.scene == to) s.scene = n; changed (); } } else if (t == "pause") act (PAUSE);
		else if (t == "add") add (word ("kind"), word ("target"), word ("name")); else if (t == "choose") { chosen = id; engine->select (id); state (); }
		else if (t == "flip" || t == "front" || t == "back" || t == "fill" || t == "words" || t == "remove" || t == "lock" || t == "uncrop" || t == "namesource")
		{
			auto& h = scene ().has; const auto i = std::find_if (h.begin (), h.end (), [&] (const Source& x) { return x.id == id; }); if (i == h.end ()) return; if (t == "flip") i->shown = !i->shown; else if (t == "front") { if (i != h.begin ()) std::iter_swap (i, i - 1); } else if (t == "back") { if (i + 1 != h.end ()) std::iter_swap (i, i + 1); } else if (t == "fill") { i->x = i->y = 0; i->w = i->h = 1; } else if (t == "lock") i->locked = !i->locked; else if (t == "uncrop") i->left = i->top = i->right = i->bottom = 0; else if (t == "namesource") { const auto v = word ("name").substr (0, 200); if (!v.empty ()) i->name = v; } else if (t == "words") { i->target = word ("to").substr (0, 400); } else { h.erase (i); if (chosen == id) { chosen.clear (); engine->select (""); } } changed ();
		}
		else if (t == "loud") { const int c = (int)num ("c", -1); if (c >= 0 && c < CHANNELS) { s.loud[c] = (float)std::clamp (num ("to", 1), 0.0, 2.0); engine->sound ().loud[c] = s.loud[c]; if (yes ("done")) store.keep (); } } else if (t == "mute") { const int c = (int)num ("c", -1); if (c >= 0 && c < CHANNELS) { s.mute[c] = !s.mute[c]; changed (); } } else if (t == "track") { const int c = (int)num ("c", -1); if (c >= 0 && c < CHANNELS) { s.track[c] = yes ("on"); changed (); } }
		else if (t == "set")
		{
			const std::string k = word ("key"); const std::pair<const char*, bool*> flags[] = {{"twice", &s.twice}, {"onlyGames", &s.onlyGames}, {"whole", &s.whole}, {"startup", &s.startup}, {"pointer", &s.pointer}, {"leaveMusic", &s.leaveMusic}, {"tell", &s.tell}, {"sound", &s.sound}}; for (const auto& [name, f] : flags) if (k == name) *f = yes ("on"); const std::pair<const char*, int*> nums[] = {{"seconds", &s.seconds}, {"height", &s.height}, {"fps", &s.fps}, {"quality", &s.quality}, {"room", &s.room}}; for (const auto& [name, v] : nums) if (k == name) { Settings q = s; q.fromJson ({{name, (int)num ("to", -1)}, {"scenes", s.toJson ()["scenes"]}}); *v = k == "seconds" ? q.seconds : k == "height" ? q.height : k == "fps" ? q.fps : k == "quality" ? q.quality : q.room; } if (k == "mic") s.mic = wide (word ("to")); if (k == "startup") startWithWindows (); changed ();
		}
		else if (t == "hear") { hearing = yes ("on"); listen (!hearing); } // (so the keys can be typed)
		else if (t == "keys") { const auto v = (int)num ("vk", -1), m = (int)num ("mod", -1); if (n >= 0 && n < ACTIONS && v >= 0 && v < 256 && m >= 0 && m < 16) { const Keys k {(UINT)v, (UINT)m}; for (auto& o : s.keys) if (v && o == k) o = {}; s.keys[n] = k; } hearing = false; listen (true); changed (); }
		else if (t == "folder") { const auto p = choose (true); if (!p.empty ()) { for (auto c : std::vector<Clip> (store.all ())) { c.file = store.at (c).wstring (); store.change (c); } s.folder = p.wstring (); store.keep (); web::close (); store.look (); pages (L"settings"); } } // (the window's opened again, so its pages can play from there)
		else if (t == "open") ShellExecuteW (nullptr, L"open", store.folder ().c_str (), nullptr, nullptr, SW_SHOWNORMAL); else if (t == "undo") { if (!bin.empty ()) bin.pop_back (); state (); } else if (t == "unmake") { if (job) job->stop = true; } else if (t == "leave") leave ();
		else if (t == "clear") { for (const auto& x : store.over ()) bin.push_back (x); SetTimer (hwnd, BIN, 10000, nullptr); state (); }
		else if (t == "join") { std::vector<Clip> v; if (const auto q = j.find ("ids"); q != j.end () && q->is_array ()) for (const auto& x : *q) if (x.is_string ()) if (const Clip* c = store.find (x)) v.push_back (*c); std::stable_sort (v.begin (), v.end (), [] (const Clip& a, const Clip& b) { return a.at < b.at; }); if (v.size () > 1) makeClip (v, {{"then", "save"}}); }
		else if (const Clip* c = id.empty () ? nullptr : store.find (id))
		{
			std::error_code no; if (t == "clip") { opened = id; showClip (); } else if (t == "make") makeClip ({*c}, j); else if (t == "star") { Clip q = *c; q.star = yes ("on"); store.change (q); state (); } else if (t == "name") { Clip q = *c; const auto w = word ("name").substr (0, 200); if (w.find_first_not_of (' ') != std::string::npos) { q.name = w; store.change (q); } state (); } else if (t == "bin") { bin.push_back (id); SetTimer (hwnd, BIN, 10000, nullptr); state (); }
			else if (t == "copy") sorry (copyFile (store.at (*c)) ? "Copied. Paste it anywhere." : "Another program is using the clipboard. Try again."); else if (t == "nabbit") toNabbit (*c, false); else if (t == "friend") { if ((double)fs::file_size (store.at (*c), no) > MOST * 1e6) { sorry ("Making it small enough to send\u2026"); makeClip ({*c}, {{"then", "friend"}}); } else toNabbit (*c, true); }
			else if (t == "show") { PIDLIST_ABSOLUTE p = nullptr; if (SUCCEEDED (SHParseDisplayName (store.at (*c).c_str (), nullptr, &p, 0, nullptr))) { SHOpenFolderAndSelectItems (p, 0, nullptr, 0); CoTaskMemFree (p); } }
		}
	}
	LRESULT message (UINT m, WPARAM w, LPARAM l)
	{
		if (m == taskbar) { tray (NIM_ADD); return 0; }
		switch (m)
		{
			case WM_HOTKEY: if (w == SAVE + 1) tap (); else if (w >= 1 && w <= ACTIONS) act ((int)w - 1); else if (menu && w >= 50 && w < 54) { if (w == 50) menu->step (-1); else if (w == 51) menu->step (1); else if (w == 52) menu->enter (); else menu->close (); } return 0;
			case KEPT: { const std::unique_ptr<Kept> k ((Kept*)l); kept (*k); return 0; } case MADE: made (); return 0; case GAMED: state (); return 0;
			case SPLIT: if (split) { if (split->thread.joinable ()) split->thread.join (); if (split->ok && split->id == opened) { json u = json::array (); if (const Clip* c = store.find (opened)) for (size_t i = 1; i < c->sounds.size (); i++) u.push_back ("https://sounds.nabbit/" + escaped (opened) + "/" + std::to_string (i) + ".wav"); web::send ({{"t", "wavs"}, {"id", opened}, {"urls", u}}); } split.reset (); } return 0;
			case TRAY: if (l == WM_LBUTTONUP) pages (L"main"); else if (l == WM_RBUTTONUP) showMenu (true); return 0; case OPEN: pages (L"main"); return 0;
			case REAP: std::erase_if (windows_, [this] (const auto& x) { return !x->hwnd && x.get () != menu && x.get () != dot; }); if (told && std::none_of (windows_.begin (), windows_.end (), [this] (const auto& x) { return x.get () == told; })) told = nullptr; return 0;
			case WM_TIMER: if (w == TWICE) { KillTimer (hwnd, TWICE); if (tapped > 0) { const double t = tapped; tapped = 0; save (store.set.seconds, t); } } else if (w == BIN) { empty (); state (); } else if (w == BEAT) beat (); else if (w == PART) { if (job) web::send ({{"t", "making"}, {"part", job->part.load ()}}); } else if (w == TEMP) { if (store.expire (Store::clock ())) state (); if (++ticks_ % 90 == 0) { const HANDLE h = GetCurrentProcess (); SetProcessWorkingSetSize (h, (SIZE_T)-1, (SIZE_T)-1); } } return 0;
			case WM_QUERYENDSESSION: return TRUE; case WM_ENDSESSION: if (w) { engine->stop (); Sleep (700); empty (); store.keep (); engine.reset (); } return 0;
			case WM_DESTROY: listen (false); if (icon.hWnd) Shell_NotifyIconW (NIM_DELETE, &icon); web::close (); store.keep (); PostQuitMessage (0); return 0;
			default: return DefWindowProcW (hwnd, m, w, l);
		}
	}
	static App* of (HWND h, UINT m, LPARAM l) { if (m == WM_NCCREATE) SetWindowLongPtrW (h, GWLP_USERDATA, (LONG_PTR)((CREATESTRUCTW*)l)->lpCreateParams); return (App*)GetWindowLongPtrW (h, GWLP_USERDATA); }
	static LRESULT CALLBACK proc (HWND h, UINT m, WPARAM w, LPARAM l) { App* a = of (h, m, l); if (a && m == WM_NCCREATE) a->hwnd = h; return a ? a->message (m, w, l) : DefWindowProcW (h, m, w, l); }
	static LRESULT CALLBACK viewProc (HWND h, UINT m, WPARAM w, LPARAM l) { App* a = of (h, m, l); return a && a->engine ? a->onView (h, m, w, l) : DefWindowProcW (h, m, w, l); }
};

static Image desktop () // what's really on the screen, for the build's own check
{
	const int w = GetSystemMetrics (SM_CXSCREEN), h = GetSystemMetrics (SM_CYSCREEN); Image i (w, h); const HDC s = GetDC (nullptr), d = CreateCompatibleDC (s); BITMAPINFO b {}; b.bmiHeader = {sizeof (BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB}; void* p = nullptr; const HBITMAP m = CreateDIBSection (d, &b, DIB_RGB_COLORS, &p, nullptr, 0); const HGDIOBJ o = SelectObject (d, m); BitBlt (d, 0, 0, w, h, s, 0, 0, SRCCOPY | CAPTUREBLT); GdiFlush (); for (size_t k = 0; k < i.px.size (); k++) i.px[k] = ((uint32_t*)p)[k] | 0xFF000000u; SelectObject (d, o); DeleteObject (m); DeleteDC (d); ReleaseDC (nullptr, s); return i;
}
static uint64_t versionOf (const std::wstring& f) { DWORD no = 0; const DWORD n = GetFileVersionInfoSizeW (f.c_str (), &no); std::vector<char> d (n); VS_FIXEDFILEINFO* v = nullptr; UINT k = 0; return n && GetFileVersionInfoW (f.c_str (), 0, n, d.data ()) && VerQueryValueW (d.data (), L"\\", (void**)&v, &k) && v ? (uint64_t)v->dwFileVersionMS << 32 | v->dwFileVersionLS : 0; }
static uint32_t builtAt (const std::wstring& f) // when it was built, as it says itself
{
	std::ifstream i (fs::path (f), std::ios::binary); uint32_t at = 0, t = 0; i.seekg (0x3C); i.read ((char*)&at, 4); i.seekg ((std::streamoff)at + 8); i.read ((char*)&t, 4); return i ? t : 0;
}
static bool takeOver (HWND h) // an older Nabbed is still running (it starts with Windows, from wherever it was then): that one closes, and what it was recording is kept
{
	DWORD id = 0, n = 2048; GetWindowThreadProcessId (h, &id); const HANDLE p = OpenProcess (PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE, FALSE, id); if (!p) return false; wchar_t me[2048] = L"", it[2048] = L""; GetModuleFileNameW (nullptr, me, 2048); QueryFullProcessImageNameW (p, 0, it, &n); const uint64_t mine = versionOf (me), its = versionOf (it); const bool gone = its && (mine > its || (mine == its && builtAt (me) > builtAt (it) && builtAt (it))) && PostMessageW (h, WM_CLOSE, 0, 0) && WaitForSingleObject (p, 15000) == WAIT_OBJECT_0; CloseHandle (p); return gone;
}
int WINAPI wWinMain (HINSTANCE me, HINSTANCE, PWSTR, int)
{
	fs::path data = special (FOLDERID_RoamingAppData) / L"Nabbit" / L"Nabbed", cache = special (FOLDERID_LocalAppData) / L"Nabbit" / L"Nabbed", films = special (FOLDERID_Videos) / L"Nabbit" / L"Nabbed", shots = special (FOLDERID_Pictures) / L"Nabbit" / L"Nabbshots", check, pics; bool quiet = false; int n = 0; LPWSTR* a = CommandLineToArgvW (GetCommandLineW (), &n);
	for (int i = 1; i < n; i++) { if (!wcscmp (a[i], L"--quiet")) quiet = true; if (!wcscmp (a[i], L"--check") && i + 2 < n) { check = fs::absolute (a[i + 1]); pics = fs::absolute (a[i + 2]); } } LocalFree (a);
	if (check.empty ()) { CreateMutexW (nullptr, TRUE, L"NabbitNabbed"); if (GetLastError () == ERROR_ALREADY_EXISTS) { const HWND h = FindWindowW (L"NabbitNabbed", nullptr); if (!h || !takeOver (h)) { if (h) { AllowSetForegroundWindow (ASFW_ANY); PostMessageW (h, OPEN, 0, 0); } return 0; } } } else { data = check / L"data"; cache = check / L"cache"; films = check / L"films"; shots = check / L"shots"; }
	if (FAILED (OleInitialize (nullptr))) return 1; int code = 0;
	{
		if (!check.empty ()) // a made-up game, some clips of it, and a picture of each page
		{
			Store s (data, films); s.set.welcomed = true; s.set.onlyGames = false; s.set.height = 720; s.set.fps = 30; s.set.seconds = 15; s.set.mute[MUSIC] = true; s.set.scenes[0].name = "Playing"; s.set.scenes[0].has = {{"c", "words", "NOW RECORDING", "Words", 0.3, 0.86, 0.4, 0.09}, {"g", "picture", utf8 ((pics / L"keep.png").wstring ()), "Hollow Keep", 0, 0, 1, 1}}; s.keep (); int i = 0; for (const auto& [name, game, file, long_, star] : std::initializer_list<std::tuple<const char*, const char*, const wchar_t*, double, bool>> {{"Every coin", "Mossfall", L"moss.png", 120, true}, {"Last corner", "Night Circuit", L"road.png", 30, false}, {"Ambush", "Hollow Keep", L"keep.png", 30, true}}) { Clip c; c.id = "x" + std::to_string (++i); c.name = name; c.game = game; c.at = Store::clock () - (4 - i) * 80000; c.file = (films / wide (game) / (wide (name) + L".mp4")).wstring (); c.length = long_; c.w = 1280; c.h = 800; c.star = star; c.sounds = {"Everything", "Desktop", "Voice chat", "Mic", "Music"}; writeFile (c.file, std::vector<uint8_t> (90000)); s.add (c); std::error_code no; fs::create_directories (cache / L"Looks", no); fs::copy_file (pics / file, cache / L"Looks" / (wide (c.id) + L".jpg"), no); }
		}
		App app (me, data, films, cache, shots, !check.empty ()); if (check.empty ()) app.start (quiet);
		else
		{
			const auto png = [&] (const wchar_t* f) { return [&check, f] { writeFile (check / f, encode (desktop (), Kind::png)); }; };
			web::pictures (check, {{L"nabbedGo('main')", 6000, [&] { const Image i = desktop (); writeFile (check / L"1-main.png", encode (i, Kind::png)); RECT r {}; const HWND v = FindWindowExW (web::window (), nullptr, L"NabbedView", nullptr); GetWindowRect (v, &r); const int x = (r.left + r.right) / 2, y = r.top + (r.bottom - r.top) * 45 / 100; char t[120]; snprintf (t, 120, "%d x %d, in the middle %06X", (int)(r.right - r.left), (int)(r.bottom - r.top), x >= 0 && y >= 0 && x < i.w && y < i.h ? i.at (x, y) & 0xFFFFFF : 0); writeFile (check / L"webview.txt", std::vector<uint8_t> (t, t + strlen (t))); }}, {L"tell('nab')", 4000, png (L"2-saved.png")}, {L"nabbedGo('clips')", 1500, {}}, {L"open_(state.clips[0].id)", 6000, png (L"3-trim.png")}, {L"produce('save')", 9000, {}}, {L"nabbedGo('settings')", 1500, {}}, {L"nabbedGo('main'); adding(true)", 1500, png (L"4-add.png")}, {L"adding(false)", 1000, [&] { app.sample (); }}, {L"1", 1200, png (L"5-ingame.png")}, {L"1", 300, [] { web::dark (); }}, {L"1", 6000, png (L"6-again.png")}}, [&] (int c) { code = c; PostQuitMessage (0); }); app.pages (L"main"); if (!web::isOpen ()) PostQuitMessage (0);
		}
		MSG m; while (GetMessageW (&m, nullptr, 0, 0) > 0) { TranslateMessage (&m); DispatchMessageW (&m); } if (!check.empty ()) web::close ();
	}
	OleUninitialize (); return code;
}
