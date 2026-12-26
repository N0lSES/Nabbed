#include "engine.h"
#include "image.h"

namespace nabbed
{
int bitsFor (int w, int h, int fps, double q) { return (int)std::clamp ((double)w * h * fps * 0.16 * q, 2e6, 1.6e8); }

// ---------- Holding on ----------
void Held::add (const Packet& p)
{
	const bool picture = p.track == 0; if (all.empty () && !(picture && p.key)) return; // (it has to start with one that can)
	if (picture) { end = std::max (end, p.at); if (p.key) keys.push_back (p.at); } all.push_back (p); bytes += p.data->size ();
	while (keys.size () > 1 && keys[1] <= end - (int64_t)(keep * 90000)) { const int64_t to = keys[1]; while (!all.empty () && !(all.front ().track == 0 && all.front ().at >= to)) { bytes -= all.front ().data->size (); all.pop_front (); } keys.pop_front (); }
}
double Held::seconds () const { return keys.empty () ? 0 : std::min (keep, (double)(end - keys.front ()) / 90000); }
std::vector<Packet> Held::last (double s, int64_t to) const
{
	std::vector<Packet> v; if (keys.empty ()) return v; int64_t a = keys.front (); for (const int64_t k : keys) if (k <= to - (int64_t)(s * 90000)) a = k;
	for (const auto& p : all) { const int64_t t = p.track ? p.at * 90000 / 48000 : p.at; if (t >= a - (p.track ? 960 : 0) && t < to) v.push_back (p); } return v; // (half a moment of sound before is nearer than half after)
}

// ---------- Writing ----------
Writer::Writer (fs::path t, Shape s, int64_t f, std::function<void (End)> d, const std::vector<Packet>& first) : from (f), to (std::move (t)), shape (std::move (s)), done (std::move (d))
{
	for (Packet p : first) if (fit (p)) todo.push_back (std::move (p));
	thread = std::thread ([this]
	{
		std::error_code no; fs::create_directories (to.parent_path (), no); Mp4 out; if (!out.open (_wfopen (to.c_str (), L"wb"), shape)) bad = true;
		for (;;) { Packet p; { std::unique_lock l (lock); wake.wait (l, [this] { return last || !todo.empty (); }); if (todo.empty ()) break; p = std::move (todo.front ()); todo.pop_front (); } if (!bad && !out.add (p)) bad = true; }
		End e {to, false, out.length (), }; e.ok = out.finish () && !bad; e.length = out.length (); if (!e.ok && e.length < 0.5) fs::remove (to, no); if (done) done (e);
	});
}
bool Writer::fit (Packet& p) const { p.at -= p.track ? from * 48000 / 90000 : from; if (p.at < 0) { if (!p.track || p.at < -512) return false; p.at = 0; } return true; }
void Writer::add (Packet p) { if (!fit (p)) return; { std::lock_guard l (lock); if (last || todo.size () > 400000) { if (!last) bad = true; return; } todo.push_back (std::move (p)); } wake.notify_all (); }
void Writer::close () { { std::lock_guard l (lock); last = true; } wake.notify_all (); }
Writer::~Writer () { close (); if (thread.joinable ()) thread.join (); }

// ---------- The rest of it ----------
Engine::Engine (Out o) : out (std::move (o))
{
	{ struct { ULONG version = 1, which = 5, on = 0; } p; using F = BOOL (WINAPI*) (HANDLE, int, void*, DWORD); static const auto f = (F)(void*)GetProcAddress (GetModuleHandleW (L"kernel32.dll"), "SetProcessInformation"); if (f) f (GetCurrentProcess (), 4, &p, sizeof p); } // (Windows slows down programs whose window can't be seen, and their timers. Not this one)
	nabbed::now (); Ui::get (); ears = std::make_unique<Listener> ([] { return nabbed::now (); }, [this] (int64_t a, const float* const e[], const float* m) { heard (a, e, m); }); watching = std::thread ([this] { watch (); }); thread = std::thread ([this] { run (); });
}
Engine::~Engine () { stop (); quit = true; thread.join (); watching.join (); ears.reset (); writing.clear (); }
void Engine::set (const Config& c) { std::lock_guard l (lock); want = c; }
void Engine::scene (const Scene& s, bool fade) { std::lock_guard l (lock); scene_ = s; newScene = true; fade_ = fade_ || fade; }
void Engine::pause (bool on)
{
	std::lock_guard l (lock); if (!roll || !roll->file || roll->end) return; auto& g = *roll->gaps; const bool now_paused = !g.empty () && g.back ().b == OPEN; if (on && !now_paused) g.push_back ({(int64_t)(nabbed::now () * 90000), OPEN}); else if (now_paused) roll->back = !on; // (it goes on at the next picture that can start one)
}
void Engine::view (HWND h) { std::lock_guard l (lock); at = h; }
void Engine::select (std::string id) { std::lock_guard l (lock); chosen = std::move (id); }
Game Engine::game () { std::lock_guard l (lock); return now_; }
std::map<std::string, Area> Engine::places () { std::lock_guard l (lock); return where; }
Status Engine::status () { std::lock_guard l (lock); Status s = st; s.held = speak && have.hold ? held.seconds () : 0; s.memory = (double)held.size (); s.recording = rolling; s.recorded = roll && roll->file ? nabbed::now () - (double)roll->file->from / 90000 : 0; if (roll) for (const auto& g : *roll->gaps) { s.recorded -= (g.b == OPEN ? nabbed::now () : (double)g.b / 90000) - (double)g.a / 90000; s.paused = g.b == OPEN && !roll->back; } s.game = now_.name; return s; }
Image Engine::shot (int w) { Image i; const HANDLE e = CreateEventW (nullptr, TRUE, FALSE, nullptr); { std::lock_guard l (lock); copies.push_back ({w, &i, e}); } if (WaitForSingleObject (e, 2000) != WAIT_OBJECT_0) { std::lock_guard l (lock); std::erase_if (copies, [&] (const Copy& c) { return c.done == e; }); } CloseHandle (e); return i; }
void Engine::mark () { std::lock_guard l (lock); marks.push_back (nabbed::now ()); if (marks.size () > 5000) marks.erase (marks.begin ()); }
std::vector<double> Engine::marksIn (double a, double b) const { std::vector<double> v; for (const double m : marks) if (m >= a && m <= b) v.push_back (m - a); return v; }
bool Engine::save (double s, const fs::path& to, double when)
{
	Image look = shot (640); std::lock_guard l (lock); if (!speak || held.seconds () < 0.5) return false; asks.push_back ({when > 0 ? when : nabbed::now (), s, to, std::move (look), now_.name}); return true;
}
bool Engine::record (const fs::path& to) { std::lock_guard l (lock); if (roll || quit) return false; roll = std::make_unique<Roll> (); roll->to = to; roll->asked = nabbed::now (); roll->game = now_.name; rolling = true; return true; }
void Engine::stop () { std::lock_guard l (lock); if (roll && !roll->end) roll->end = nabbed::now (); rolling = false; }
Shape Engine::shapeNow () const { Shape s; s.w = stage.w; s.h = stage.h; s.fps = have.fps; s.sps = pack->sps; s.pps = pack->pps; s.sounds = names; return s; }

void Engine::packed (const Packet& p) // (locked)
{
	if (!p.track) seenTo = (double)p.at / 90000; if (have.hold) held.add (p);
	if (!roll) return; if (!roll->file && !p.track && p.key && !pack->sps.empty () && (double)p.at / 90000 >= roll->asked - 1)
	{
		const fs::path to = roll->to; const double t0 = (double)p.at / 90000; roll->file = std::make_unique<Writer> (to, shapeNow (), p.at, [this, t0, gaps = roll->gaps, look = roll->look, game = roll->game, s = names, w = stage.w, h = stage.h] (Writer::End e)
		{
			Kept k; k.file = e.to; k.ok = e.ok; k.whole = true; k.length = e.length; k.game = game; k.sounds = s; k.w = w; k.h = h; { std::lock_guard l (lock); int64_t less = 0; for (const auto& g : *gaps) if (g.b != OPEN) less += g.b - g.a; for (double m : marksIn (0, t0 + e.length + (double)less / 90000)) { double off = 0; for (const auto& g : *gaps) if (m * 90000 >= (double)g.a) off += std::min (m, g.b == OPEN ? m : (double)g.b / 90000) - (double)g.a / 90000; if (m >= t0) k.marks.push_back (m - t0 - off); } k.look = *look; } if (!e.ok) k.problem = L"The recording couldn't all be written. Is there room on the disk?"; out.kept (std::move (k));
		});
	}
	const int64_t when = p.track ? p.at * 90000 / 48000 : p.at; if (!roll->file || (roll->end && (double)when / 90000 > roll->end)) return; if (roll->back && !p.track && p.key && when > roll->gaps->back ().a) { roll->gaps->back ().b = when; roll->back = false; }
	int64_t less = 0; for (const auto& g : *roll->gaps) { if (when >= g.a && when < g.b) return; if (when >= g.b) less += g.b - g.a; } Packet q = p; q.at -= p.track ? less * 48000 / 90000 : less; roll->file->add (std::move (q));
}
void Engine::settle (double to) // (locked) whatever was waiting for its sound to arrive. to: how far that is
{
	std::erase_if (asks, [&] (Ask& a)
	{
		if (to < a.at || (to < 1e11 && seenTo < a.at - 0.05 && nabbed::now () - a.at < 2.5)) return false; const auto v = held.last (a.seconds, (int64_t)(a.at * 90000)); int64_t t0 = -1; for (const auto& p : v) if (!p.track) { t0 = p.at; break; }
		if (t0 < 0 || !pack || pack->sps.empty ()) { Kept k; k.problem = L"There was nothing to save yet."; std::thread ([this, k] { out.kept (k); }).detach (); return true; }
		auto w = std::make_unique<Writer> (a.to, shapeNow (), t0, [this, look = std::move (a.look), game = a.game, m = marksIn ((double)t0 / 90000, a.at), s = names, ww = stage.w, hh = stage.h] (Writer::End e) { Kept k; k.file = e.to; k.ok = e.ok; k.length = e.length; k.marks = m; k.look = look; k.game = game; k.sounds = s; k.w = ww; k.h = hh; if (!e.ok) k.problem = L"The clip couldn't be written. Is there room on the disk?"; out.kept (std::move (k)); }, v);
		w->close (); writing.push_back (std::move (w)); return true;
	});
	if (roll && roll->end && to >= roll->end && (to > 1e11 || seenTo >= roll->end - 0.05 || nabbed::now () - roll->end > 1.8)) { if (roll->file) { roll->file->close (); writing.push_back (std::move (roll->file)); } else { Kept k; k.whole = true; k.problem = L"It stopped before there was anything to record."; std::thread ([this, k] { out.kept (k); }).detach (); } roll.reset (); }
}
void Engine::heard (int64_t a, const float* const each[], const float* mix)
{
	std::lock_guard v (voice); { std::lock_guard l (lock); if (!speak) { block = -1; return; } } std::vector<int16_t> d (Listener::BLOCK * 2); std::vector<Packet> ready; // (packing it takes a moment, and drawing doesn't wait for that)
	if (voices.empty ()) { for (size_t i = 0; i < from.size (); i++) { auto v = Voice::make (i ? 128000 : 192000); if (!v) { voices.clear (); std::lock_guard l (lock); speak = false; st.problem = L"Windows couldn't pack the sound. Some versions need the Media Feature Pack."; return; } voices.push_back (std::move (v)); } said.assign (voices.size (), a); block = a; }
	if (a != block) { for (auto& s : said) s += a - block; } block = a + (int64_t)Listener::BLOCK;
	for (size_t i = 0; i < voices.size (); i++) { const float* p = from[i] < 0 ? mix : each[from[i]]; for (size_t k = 0; k < d.size (); k++) d[k] = (int16_t)std::lround (std::clamp (p[k], -1.f, 1.f) * 32767); for (auto& b : voices[i]->give (d.data (), Listener::BLOCK)) { Packet q; q.track = (int)i + 1; q.at = said[i]; q.key = true; q.data = std::make_shared<Bytes> (std::move (b)); said[i] += 1024; if (q.at >= 0) ready.push_back (std::move (q)); } }
	std::lock_guard l (lock); for (const auto& q : ready) packed (q); settle ((double)(block - 2048) / 48000);
}
std::wstring Engine::about () const // the card and the screen, for the log
{
	std::wstring t; Com<IDXGIDevice> g; Com<IDXGIAdapter> a; DXGI_ADAPTER_DESC d {}; if (SUCCEEDED (stage.dev.as (g)) && SUCCEEDED (g->GetAdapter (a.put ())) && SUCCEEDED (a->GetDesc (&d))) t = std::wstring (L", ") + d.Description;
	for (const auto& m : mons) { DEVMODEW q {}; q.dmSize = sizeof q; if (EnumDisplaySettingsW (m.device.c_str (), ENUM_CURRENT_SETTINGS, &q)) t += L", screen " + std::to_wstring (q.dmPelsWidth) + L"x" + std::to_wstring (q.dmPelsHeight) + L" at " + std::to_wstring (q.dmDisplayFrequency); } return t;
}
void Engine::watch () // the screens and the games. It means asking about every window there is and reading from the disk, so drawing never waits for it
{
	SetThreadPriority (GetCurrentThread (), THREAD_PRIORITY_BELOW_NORMAL);
	for (int i = 0; !quit; i++)
	{
		HWND v; Game g; std::vector<std::wstring> also; { std::lock_guard l (lock); v = at; g = found; also = want.games; }
		{ const HWND f = GetForegroundWindow (); RECT a {}, b {}, x {}; covered = v && f && f != GetAncestor (v, GA_ROOT) && !IsIconic (f) && !(GetWindowLongPtrW (f, GWL_EXSTYLE) & WS_EX_TRANSPARENT) && GetWindowRect (v, &a) && GetWindowRect (f, &b) && UnionRect (&x, &a, &b) && EqualRect (&x, &b); } // (something's in front of the whole of the picture: no use drawing it there)
		if (i % 5 == 0) { auto s = screens (); Game n = pretend ? Game {GetDesktopWindow (), 1, L"x", L"x"} : findGame (g, also); std::lock_guard l (lock); found = std::move (n); foundScreens = std::move (s); looked = true; } Sleep (100);
	}
}
bool Engine::begin () // the encoder, and everything that goes with it
{
	const Pack::Want w {stage.w, stage.h, have.fps, bitsFor (stage.w, stage.h, have.fps, have.quality)}; auto p = Pack::make (stage.dev.p, w, skip, using_); std::lock_guard v (voice); std::lock_guard l (lock); pack = std::move (p); last = -1; held.clear ();
	if (out.log) out.log ((pack ? L"started: Nabbed " + wide (NABBED_VERSION) + L", " + pack->name + (pack->card ? L" (card)" : L" (processor)") + (stage.warp ? L", drawn by the processor" : L"") + L", " + stage.turn : std::wstring (L"no encoder")) + L", " + std::to_wstring (w.w) + L"x" + std::to_wstring (w.h) + L" at " + std::to_wstring (w.fps) + about () + (Pack::tried.empty () ? L"" : L". " + Pack::tried)); missedBefore = 0; logAt = nabbed::now (); slowest = 0; packedFrames = 0; stage.seen (); based = false; since = checkAt = nabbed::now (); checkMissed = checkAll = 0;
	if (!pack) { st.problem = L"Windows couldn't make the video. Some versions need the Media Feature Pack."; return false; }
	names = {"Everything"}; from = {-1}; for (int c = 0; c < CHANNELS; c++) if (have.track[c] && !ears->leave[c]) { names.push_back (CHANNEL[c]); from.push_back (c); } voices.clear (); block = -1; speak = true; st.card = pack->card; st.encoder = pack->name; st.problem.clear (); st.missed = st.all = 0; late = lateBefore = 0; most = 0; return true;
}
void Engine::line (bool seen, bool playing)
{
	if (!pack || !out.log) return; int64_t m; { std::lock_guard l (lock); m = st.missed; } const auto q = stage.seen (); const double t = std::max (0.001, nabbed::now () - logAt); wchar_t s[420]; swprintf (s, 420, L"%.1f fps, %lld missed (%lld late, %lld the encoder had no room for), slowest %.0f ms, encoder at most %.0f ms behind. New pictures: %.1f a second of %.1f that came, at most %.0f ms without one%ls%ls", packedFrames / t, (long long)(m - missedBefore), (long long)(late - lateBefore), (long long)(m - missedBefore - late + lateBefore), slowest * 1000, most * 1000, (double)q.fresh / t, (double)q.came / t, q.still * 1000, playing ? L", in a game" : L"", seen ? L", window open" : L"");
	const auto w = pack->times (); out.log (s + (w.empty () ? L"" : L". A picture: " + w)); missedBefore = m; lateBefore = late; most = 0; logAt = nabbed::now (); slowest = 0; packedFrames = 0;
}
void Engine::trying (bool playing)
{
	const double t = nabbed::now (); int64_t m, all; { std::lock_guard l (lock); m = st.missed; all = st.all; }
	if (at_ < 0)
	{
		if (!playing || !pack->nvidia) { checkAt = t; checkMissed = m; checkAll = all; return; } if (t - checkAt < 4 * pace) return; const double lost = (double)(m - checkMissed) / (double)std::max<int64_t> (1, all - checkAll); checkAt = t; checkMissed = m; checkAll = all;
		if (!tried && lost > (have.way.empty () ? 0.05 : 0.15)) trouble = true; return;
	}
	const char* const now_on = WAYS[at_ % N]; const bool does = pack->way == now_on; if (!playing) { since = t; based = false; return; } // (back at the desktop: this one starts over)
	if (does && !based) { if (t - since < 1.5 * pace) return; based = true; base = m; baseAll = all; return; } if (does && t - since < 6 * pace) return;
	const double got = does ? 1 - (double)(m - base) / (double)std::max<int64_t> (1, all - baseAll) : 0; sum[at_ % N] += got / ROUNDS; if (out.log) { wchar_t w[80]; swprintf (w, 80, L"tried %ls: %.0f in a hundred got through", wide (now_on).c_str (), got * 100); out.log (w); } line (false, true);
	if (++at_ < N * ROUNDS) using_ = WAYS[at_ % N]; else { at_ = -1; double best = 0; for (const double x : sum) best = std::max (best, x); for (int i = 0; i < N; i++) if (sum[i] >= best - 0.02) { using_ = WAYS[i]; break; } if (out.log) out.log (L"keeping " + wide (using_)); if (out.learned) out.learned (using_); } skip = 0; broke = 0; end (false);
}
void Engine::end (bool keepRoll)
{
	if (pack && nabbed::now () - logAt > 2) line (false, false);
	std::lock_guard v (voice); std::lock_guard l (lock); if (!pack) return; for (const auto& p : pack->take ()) packed (p); settle (1e12); asks.clear (); speak = false; if (roll && roll->file) { roll->file->close (); writing.push_back (std::move (roll->file)); if (keepRoll && !roll->end) { fs::path n = roll->to; std::error_code no; int i = 2; do n.replace_filename (roll->to.stem ().wstring () + L" part " + std::to_wstring (i++) + roll->to.extension ().wstring ()); while (fs::exists (n, no)); roll->to = n; roll->asked = nabbed::now (); } else { roll.reset (); rolling = false; } }
	pack.reset (); voices.clear (); held.clear (); last = -1;
}
void Engine::run ()
{
	CoInitializeEx (nullptr, COINIT_MULTITHREADED); SetThreadPriority (GetCurrentThread (), THREAD_PRIORITY_HIGHEST); hurry (L"Capture"); timer = CreateWaitableTimerExW (nullptr, nullptr, 2 /* high resolution */, TIMER_ALL_ACCESS); if (!timer) timer = CreateWaitableTimerW (nullptr, FALSE, nullptr);
	while (!quit)
	{
		if (stage.start (1280, 720)) { while (!quit && !stage.lost ()) turn (); } else { { std::lock_guard l (lock); st.problem = L"The graphics card couldn't be used."; } Sleep (2000); }
		end (!quit); chain = {}; shownAt = nullptr; stage = {}; mons.clear (); if (!quit) Sleep (300); // (its driver was updated, or it stopped answering)
	}
	{ std::lock_guard l (lock); for (auto& c : copies) SetEvent (c.done); copies.clear (); } if (timer) CloseHandle (timer); CoUninitialize ();
}
void Engine::turn ()
{
	Config c; HWND v; bool rec; Game g; { std::lock_guard l (lock); c = want; v = at; rec = roll != nullptr; g = now_; if (newScene) { stage.set (scene_, fade_); newScene = fade_ = false; } }
	const double t = nabbed::now (); bool ready; Game fresh; std::vector<Screen> m; { std::lock_guard l (lock); ready = looked; fresh = found; m = foundScreens; } if (!ready) { Sleep (5); return; }
	const auto same = [] (const std::vector<Screen>& a, const std::vector<Screen>& b) { return a.size () == b.size () && std::equal (a.begin (), a.end (), b.begin (), [] (const Screen& p, const Screen& q) { return p.h == q.h && p.device == q.device && p.box.w == q.box.w && p.box.h == q.box.h; }); }; if (!same (m, mons)) { mons = m; stage.know (std::move (m)); }
	if (!(fresh == g)) { { std::lock_guard l (lock); now_ = fresh; } const bool was = (bool)g; if (c.whole && was && fresh.h != g.h && rec) stop (); if (c.whole && fresh && fresh.h != g.h && !rec && out.place) record (out.place (fresh.name)); g = fresh; if (out.game) out.game (); }
	const bool seen = v && IsWindowVisible (v) && !IsIconic (GetAncestor (v, GA_ROOT)) && !covered, hold = c.hold && (!c.onlyGames || g);
	if (at_ >= 0 && (rec || !g)) { at_ = -1; tried = false; using_ = c.way.empty () ? WAYS[0] : c.way; end (false); } // (a recording comes first, and without a game there's nothing to learn)
	if (at_ < 0 && trouble && !rec && g && (pretend || GetForegroundWindow () == g.h)) { trouble = false; tried = true; at_ = 0; std::fill (sum, sum + N, 0.0); using_ = WAYS[0]; skip = 0; end (false); if (out.learned) out.learned (""); }
	if (!pack && at_ < 0 && !tried && !c.way.empty ()) using_ = c.way;
	const bool packing = hold || rec || at_ >= 0; bool copying; { std::lock_guard l (lock); copying = !copies.empty (); }
	if (rec) { c.h = have.h; c.fps = have.fps; c.quality = have.quality; std::copy (have.track, have.track + CHANNELS, c.track); } // (a recording stays as it was started)
	else if (c.h != have.h || c.fps != have.fps || c.quality != have.quality || !std::equal (c.track, c.track + CHANNELS, have.track)) { end (false); skip = 0; }
	{ std::lock_guard l (lock); if (!hold) held.clear (); have = c; have.hold = hold; } Grab::every = 5000000 / std::max (1, c.fps); if (!packing && pack) end (false); ears->on (packing || seen); { std::lock_guard l (lock); held.keep = std::max (c.seconds, 5.0); st.on = packing; }
	if (!packing && !seen && !copying) { stage.rest (); stage.places.clear (); if (chain) { chain = {}; shownAt = nullptr; } Sleep (60); return; }
	int hh = have.h, ww; { const Box b = mons.empty () ? Box {0, 0, 1920, 1080} : mons[0].box; if (!hh || hh > b.h) hh = b.h; ww = (int)std::lround ((double)hh * b.w / b.h); const double k = std::min (1.0, 4096.0 / ww); ww = (int)(ww * k) & ~1; hh = (int)(hh * k) & ~1; } if (!pack && (ww != stage.w || hh != stage.h) && !stage.size (ww, hh)) { Sleep (200); return; }
	if (packing && !pack && !begin ()) { { std::lock_guard l (lock); if (roll) { Kept k; k.whole = true; k.problem = st.problem; std::thread ([this, k] { out.kept (k); }).detach (); roll.reset (); rolling = false; } } Sleep (1000); return; }
	const int fps = packing ? have.fps : 30; int64_t n = (int64_t)(nabbed::now () * fps); if (startedAt != fps) { startedAt = fps; last = n - 1; }
	if (n <= last) { LARGE_INTEGER w; w.QuadPart = -(int64_t)std::max (1000.0, ((double)(last + 1) / fps - nabbed::now ()) * 1e7); SetWaitableTimer (timer, &w, 0, nullptr, nullptr, FALSE); WaitForSingleObject (timer, 100); n = (int64_t)(nabbed::now () * fps); if (n <= last) return; }
	const int64_t skipped = last < 0 ? 0 : n - last - 1; last = n; const double t0 = nabbed::now (); stage.draw (g, have.pointer); frames++;
	if (pack)
	{
		bool full = false; { std::lock_guard l (lock); if (roll && (!roll->file || roll->back)) pack->key (); } full = !pack->give (stage.picture (), n); auto ready = pack->take (); std::lock_guard l (lock); st.missed += skipped + full; st.all += skipped + 1; late += skipped; most = std::max (most, pack->behind ()); for (const auto& p : ready) packed (p); if (!speak && ears) settle (nabbed::now ());
		if (roll && roll->file && roll->file->failed ()) { roll->end = 0.001; rolling = false; } if (!asks.empty () && nabbed::now () - asks.front ().at > 3) settle (nabbed::now ()); // (no sound to wait for)
		if (roll && roll->end && nabbed::now () - roll->end > 2) settle (nabbed::now ());
	}
	if (pack && pack->broken ()) { if (out.log) out.log (L"stopped: " + pack->name + L", " + pack->why); if (!pack->again && (!pack->worked () || ++broke > 3)) { skip++; broke = 0; } end (true); } // (once more if it did work, and then the next way of doing it)
	const double took = nabbed::now () - t0; slowest = std::max (slowest, took); packedFrames++;
	const bool playing = g && (pretend || GetForegroundWindow () == g.h); if (pack && nabbed::now () - logAt >= 30) line (seen, playing); if (pack) trying (playing);
	{
		std::vector<Copy> todo; { std::lock_guard l (lock); todo = std::exchange (copies, {}); where = stage.places; st.empty = stage.empty; st.w = stage.w; st.h = stage.h; if (t - fpsAt >= 1) { st.fps = (int)std::lround (frames / (t - fpsAt)); frames = 0; fpsAt = t; } if (roll && roll->file && !*roll->look && nabbed::now () - roll->asked > 1.5) *roll->look = stage.copy (640); for (auto& q : todo) { *q.to = stage.copy (q.w ? q.w : stage.w); SetEvent (q.done); } }
	}
	if (seen && (!pack || nabbed::now () - shownWhen > 0.03)) { shownWhen = nabbed::now (); show (); } // (30 a second is plenty for looking)
	std::vector<std::unique_ptr<Writer>> gone; { std::lock_guard l (lock); if (writing.size () > 6) { gone.push_back (std::move (writing.front ())); writing.erase (writing.begin ()); } }
}
void Engine::show () // the preview
{
	HWND v; std::string id; { std::lock_guard l (lock); v = at; id = chosen; } if (!v) return; RECT r {}; GetClientRect (v, &r); const UINT a = (UINT)std::max (8L, r.right), b = (UINT)std::max (8L, r.bottom);
	if (chain && shownAt != v) chain = {};
	if (!chain)
	{
		Com<IDXGIDevice> g; Com<IDXGIAdapter> ad; Com<IDXGIFactory2> f; if (FAILED (stage.dev.as (g)) || FAILED (g->GetAdapter (ad.put ())) || FAILED (ad->GetParent (__uuidof (IDXGIFactory2), f.out ()))) return; DXGI_SWAP_CHAIN_DESC1 d {}; d.Width = a; d.Height = b; d.Format = DXGI_FORMAT_B8G8R8A8_UNORM; d.SampleDesc.Count = 1; d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; d.BufferCount = 2; d.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD; d.Scaling = DXGI_SCALING_STRETCH; d.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
		if (FAILED (f->CreateSwapChainForHwnd (stage.dev.p, v, &d, nullptr, nullptr, chain.put ()))) { d.BufferCount = 1; d.SwapEffect = DXGI_SWAP_EFFECT_DISCARD; if (FAILED (f->CreateSwapChainForHwnd (stage.dev.p, v, &d, nullptr, nullptr, chain.put ()))) return; } f->MakeWindowAssociation (v, DXGI_MWA_NO_ALT_ENTER); shownAt = v; chainW = a; chainH = b;
	}
	else if (a != chainW || b != chainH) { if (FAILED (chain->ResizeBuffers (0, a, b, DXGI_FORMAT_UNKNOWN, 0))) { chain = {}; return; } chainW = a; chainH = b; }
	{
		Com<IDXGISurface> s; Com<ID2D1Bitmap1> k; if (FAILED (chain->GetBuffer (0, __uuidof (IDXGISurface), s.out ()))) return; D2D1_BITMAP_PROPERTIES1 p {}; p.pixelFormat = {DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE}; p.dpiX = p.dpiY = 96; p.bitmapOptions = D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW; stage.compose (); auto* d = stage.d2.p; if (FAILED (d->CreateBitmapFromDxgiSurface (s.p, &p, k.put ()))) return;
		d->SetTarget (k.p); d->BeginDraw (); const D2D1_RECT_F all {0, 0, (float)a, (float)b}; d->DrawBitmap (stage.whole.p, &all, 1, D2D1_INTERPOLATION_MODE_MULTI_SAMPLE_LINEAR, nullptr, nullptr);
		const Canvas c (d); if (const auto i = stage.places.find (id); i != stage.places.end ())
		{
			const float z = (float)GetDpiForWindow (v) / 96; const Area& q = i->second; const D2D1_RECT_F e {(float)(q.x * a), (float)(q.y * b), (float)((q.x + q.w) * a), (float)((q.y + q.h) * b)}; c.frame (e, colour::red, std::max (1.f, 2 * z)); const float n = 5 * z; for (const float x : {e.left, e.right}) for (const float y : {e.top, e.bottom}) { const float px = std::clamp (x, n, (float)a - n), py = std::clamp (y, n, (float)b - n); const D2D1_RECT_F f {px - n, py - n, px + n, py + n}; c.fill (f, colour::white); c.frame (f, colour::red, 2 * z); }
		}
		d->EndDraw (); d->SetTarget (nullptr);
	}
	chain->Present (0, DXGI_PRESENT_DO_NOT_WAIT); // (a busy card would hold up the recording otherwise)
}
} // namespace nabbed
