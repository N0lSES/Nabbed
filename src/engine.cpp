#include <map>
#include "engine.h"
#include "image.h"

namespace nabbed
{
double Steady::next (double shown, int rate)
{
	if (rate <= 0) { hz = 0; even = false; return shown; } if (rate != hz) { hz = rate; even = false; step = 1.0 / rate; off = 0.25; at = 0; } if (!at || shown < at - step || shown - at > 1) { at = shown; return shown; }
	const double k = std::max (1.0, std::round ((shown - at) / step)), e = shown - at - k * step; off += (std::min (0.5, std::abs (e) / step) - off) * 0.02; at += k * step + e * 0.1; step = std::clamp (step + e / k * 0.002, 0.98 / rate, 1.02 / rate); even = off < (even ? 0.21 : 0.17); return even ? at : shown; // (not back and forth between the two)
}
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
Shape Engine::shapeNow () const { Shape s; s.w = stage.w; s.h = stage.h; s.fps = have.fps; s.sps = sps; s.pps = pps; s.sounds = names; return s; }

void Engine::packed (const Packet& p) // (locked)
{
	if (!p.track && !pack->sps.empty () && (pack->sps != sps || pack->pps != pps)) { held.clear (); sps = pack->sps; pps = pack->pps; } // (packed another way: one file can't have both)
	if (!p.track) seenTo = (double)p.at / 90000; if (have.hold) held.add (p);
	if (!roll) return; if (!roll->file && !p.track && p.key && !sps.empty () && (double)p.at / 90000 >= roll->asked - 1)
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
		if (t0 < 0 || sps.empty ()) { Kept k; k.problem = L"There was nothing to save yet."; std::thread ([this, k] { out.kept (k); }).detach (); return true; }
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
		if (i % 20 == 19) strain.look (g.pid);
		if (i % 5 == 0) { auto s = screens (); Game n = findGame (g, also); std::lock_guard l (lock); found = std::move (n); foundScreens = std::move (s); looked = true; } Sleep (100);
	}
}
bool Engine::begin () // the encoder, and everything that goes with it
{
	const Pack::Want w {stage.w, stage.h, have.fps, bitsFor (stage.w, stage.h, have.fps, have.quality)}; auto p = Pack::make (stage.dev.p, w, skip); std::lock_guard v (voice); std::lock_guard l (lock); pack = std::move (p); last = -1;
	if (out.log) out.log ((pack ? L"started: Nabbed " + wide (NABBED_VERSION) + L", " + pack->name + (pack->card ? L" (card)" : L" (processor)") + (stage.warp ? L", drawn by the processor" : L"") + L", " + stage.turn : std::wstring (L"no encoder")) + L", " + std::to_wstring (w.w) + L"x" + std::to_wstring (w.h) + L" at " + std::to_wstring (w.fps) + about () + (Pack::tried.empty () ? L"" : L". " + Pack::tried)); missedBefore = 0; wasThen = usual = 0; gaps.clear (); hitches.clear (); hitched = 0; logAt = nabbed::now (); slowest = 0; packedFrames = 0; stage.seen (); sent = spared = 0; keyAt = (int64_t)(nabbed::now () * 90000); packs = 0; cameAt = 0; lostNow = 0;
	if (!pack) { st.problem = L"Windows couldn't make the video. Some versions need the Media Feature Pack."; return false; }
	const auto had = names; names = {"Everything"}; from = {-1}; for (int c = 0; c < CHANNELS; c++) if (have.track[c] && !ears->leave[c]) { names.push_back (CHANNEL[c]); from.push_back (c); } if (names != had) { held.clear (); sps.clear (); pps.clear (); } voices.clear (); block = -1; speak = true; st.card = pack->card; st.encoder = pack->name; st.problem.clear (); st.missed = st.all = 0; late = lateBefore = 0; most = 0; return true;
}
void Engine::line (bool seen, bool playing)
{
	if (!pack || !out.log) return; int64_t m; { std::lock_guard l (lock); m = st.missed; } const auto q = stage.seen (); const double t = std::max (0.001, nabbed::now () - logAt); wchar_t s[900]; swprintf (s, 900, L"%.1f fps, %lld missed (%lld late, %lld the encoder had no room for), %lld the same and not sent, slowest %.0f ms (and showing it %.0f), encoder at most %.0f ms behind. New pictures: %.1f a second of the %.1f there were (%ls%ls), at most %.0f ms without one (the screen showed %lld by then), %lld came as one with the next, asking took at most %.0f ms%ls%ls", packedFrames / t, (long long)(m - missedBefore), (long long)(late - lateBefore), (long long)(m - missedBefore - late + lateBefore - spared), (long long)std::exchange (spared, 0), slowest * 1000, std::exchange (preview, 0.0) * 1000, most * 1000, (double)q.fresh / t, (double)q.came / t, q.how, stage.follows () ? steady.hz && steady.even ? L", followed, at an even pace" : L", followed" : L"", q.still * 1000, (long long)q.meanwhile, (long long)q.together, q.asking * 1000, playing ? L", in a game" : L"", seen ? L", window open" : L"");
	const auto w = pack->times (); std::wstring more; if (!gaps.empty ())
	{
		std::sort (gaps.begin (), gaps.end ()); wchar_t x[200]; const auto part = [&] (double p) { return gaps[(size_t)((double)(gaps.size () - 1) * p)] * 1000; }; swprintf (x, 200, L". Between pictures: %.1f ms mostly, %.1f to %.1f for nine in ten, %.1f at most", part (0.5), part (0.05), part (0.95), part (1)); more = x;
		if (hitched) { std::map<std::wstring, int> by; std::sort (hitches.begin (), hitches.end (), [] (const Hitch& a, const Hitch& b) { return a.gap > b.gap; }); for (const auto& h : hitches) by[h.why]++; more += L". Stutters: " + std::to_wstring (hitched) + L" ("; bool first = true; for (const auto& [n, c] : by) { more += (first ? L"" : L", ") + n + L" " + std::to_wstring (c); first = false; } more += L"). The worst:"; for (size_t i = 0; i < std::min<size_t> (12, hitches.size ()); i++) { const auto& h = hitches[i]; if (h.at >= 0) swprintf (x, 200, L" [%d:%04.1f, %.0f ms, %d lost, %ls %.0f]", (int)h.at / 60, std::fmod (h.at, 60.0), h.gap * 1000, h.lost, h.why, h.took * 1000); else swprintf (x, 200, L" [%.0f ms, %d lost, %ls %.0f]", h.gap * 1000, h.lost, h.why, h.took * 1000); more += x; } }
	}
	hitches.clear (); gaps.clear (); hitched = 0; out.log (s + more + (w.empty () ? L"" : L". A picture: " + w) + strain.now ()); missedBefore = m; lateBefore = late; most = 0; logAt = nabbed::now (); slowest = 0; packedFrames = 0;
}
void Engine::end (bool keepRoll)
{
	if (pack && nabbed::now () - logAt > 2) line (false, false);
	std::lock_guard v (voice); std::lock_guard l (lock); if (!pack) return; for (const auto& p : pack->take ()) packed (p); settle (1e12); asks.clear (); speak = false; if (roll && roll->file) { roll->file->close (); writing.push_back (std::move (roll->file)); if (keepRoll && !roll->end) { fs::path n = roll->to; std::error_code no; int i = 2; do n.replace_filename (roll->to.stem ().wstring () + L" part " + std::to_wstring (i++) + roll->to.extension ().wstring ()); while (fs::exists (n, no)); roll->to = n; roll->asked = nabbed::now (); } else { roll.reset (); rolling = false; } }
	pack.reset (); voices.clear (); last = -1; // (what's held stays: another encoder that packs the same way goes on where this one stopped)
}
void Engine::run ()
{
	CoInitializeEx (nullptr, COINIT_MULTITHREADED); SetThreadPriority (GetCurrentThread (), THREAD_PRIORITY_HIGHEST); hurry (L"Capture"); timer = CreateWaitableTimerExW (nullptr, nullptr, 2 /* high resolution */, TIMER_ALL_ACCESS); if (!timer) timer = CreateWaitableTimerW (nullptr, FALSE, nullptr);
	while (!quit)
	{
		if (stage.start (1280, 720)) { while (!quit && !stage.lost ()) turn (); } else { { std::lock_guard l (lock); st.problem = L"The graphics card couldn't be used."; } Sleep (2000); }
		end (!quit); look.reset (); stage = {}; mons.clear (); if (!quit) Sleep (300); // (its driver was updated, or it stopped answering)
	}
	{ std::lock_guard l (lock); for (auto& c : copies) SetEvent (c.done); copies.clear (); } if (timer) CloseHandle (timer); CoUninitialize ();
}
void Engine::turn ()
{
	Config c; HWND v; bool rec; Game g; { std::lock_guard l (lock); c = want; v = at; rec = roll != nullptr; g = now_; if (newScene) { stage.set (scene_, fade_); newScene = fade_ = false; } }
	const double t = nabbed::now (); bool ready; Game fresh; std::vector<Screen> m; { std::lock_guard l (lock); ready = looked; fresh = found; m = foundScreens; } if (!ready) { Sleep (5); return; }
	const auto same = [] (const std::vector<Screen>& a, const std::vector<Screen>& b) { return a.size () == b.size () && std::equal (a.begin (), a.end (), b.begin (), [] (const Screen& p, const Screen& q) { return p.h == q.h && p.device == q.device && p.box.w == q.box.w && p.box.h == q.box.h && p.hz == q.hz; }); }; if (!same (m, mons)) { mons = m; stage.know (std::move (m)); }
	if (!(fresh == g)) { { std::lock_guard l (lock); now_ = fresh; } const bool was = (bool)g; if (c.whole && was && fresh.h != g.h && rec) stop (); if (c.whole && fresh && fresh.h != g.h && !rec && out.place) record (out.place (fresh.name)); g = fresh; if (out.game) out.game (); }
	const bool seen = v && IsWindowVisible (v) && !IsIconic (GetAncestor (v, GA_ROOT)) && !covered, hold = c.hold && (!c.onlyGames || g);
	const bool packing = hold || rec; bool copying; { std::lock_guard l (lock); copying = !copies.empty (); }
	if (!c.fps) c.fps = std::clamp (stage.rate (g), 24, 240);
	if (rec) { c.h = have.h; c.fps = have.fps; c.quality = have.quality; std::copy (have.track, have.track + CHANNELS, c.track); } // (a recording stays as it was started)
	else if (c.h != have.h || c.fps != have.fps || c.quality != have.quality || !std::equal (c.track, c.track + CHANNELS, have.track)) { end (false); skip = 0; }
	{ std::lock_guard l (lock); if (!hold) held.clear (); have = c; have.hold = hold; } Grab::every = 5000000 / std::max (1, c.fps); if (!packing && pack) end (false); ears->on (packing || seen); { std::lock_guard l (lock); held.keep = std::max (c.seconds, 5.0); st.on = packing; }
	if (!packing && !seen && !copying) { stage.rest (); stage.places.clear (); look.reset (); Sleep (60); return; }
	int hh = have.h, ww; { const Box b = mons.empty () ? Box {0, 0, 1920, 1080} : mons[0].box; if (!hh || hh > b.h) hh = b.h; ww = (int)std::lround ((double)hh * b.w / b.h); const double k = std::min (1.0, 4096.0 / ww); ww = (int)(ww * k) & ~1; hh = (int)(hh * k) & ~1; } if (!pack && (ww != stage.w || hh != stage.h) && !stage.size (ww, hh)) { Sleep (200); return; }
	if (packing && !pack && !begin ()) { { std::lock_guard l (lock); if (roll) { Kept k; k.whole = true; k.problem = st.problem; std::thread ([this, k] { out.kept (k); }).detach (); roll.reset (); rolling = false; } } Sleep (1000); return; }
	const int fps = packing ? have.fps : 30; int64_t due = -1, skipped = 0; const bool following = pack && stage.follows (); // due: when the picture that's to be packed now was shown, 90000 a second. -1: there's none
	const auto nap = [this] (double seconds) { const double a = nabbed::now (); LARGE_INTEGER w; w.QuadPart = -(int64_t)std::max (1000.0, seconds * 1e7); SetWaitableTimer (timer, &w, 0, nullptr, nullptr, FALSE); WaitForSingleObject (timer, 100); overslept = std::max (overslept, nabbed::now () - a - seconds); };
	if (following)
	{
		// What's shown has a pace of its own. Looked at by the clock, some of it's never seen and some is seen twice, and all of it is a little off. So
		// each one is taken when it comes, with the time it was shown, and played back it moves just as it did.
		startedAt = 0; const double end = nabbed::now () + 0.02; bool got = stage.peek (); while (!got && !quit && nabbed::now () < end) { nap (0.0015); got = stage.peek (); }
		const double u = nabbed::now (); const int64_t all = stage.shownYet (); if (all < cameAt || u - paceAt > 2) { paceFrom = all; paceAt = u; cameAt = all; } else if (u - paceAt >= 0.25) { pace = (double)(all - paceFrom) / (u - paceAt); paceFrom = all; paceAt = u; }
		if (got && stage.shownAt () != cameWhen) { cameWhen = stage.shownAt (); shownThen = steady.next (cameWhen, stage.hz ()); }
		const double gap = got ? shownThen - (double)sent / 90000 : 0; if (got && (sent <= 0 || (gap >= 0.001 && (pace <= fps * 1.2 || shownThen >= nextAt - 0.5 / pace)))) // (from a faster screen, those nearest to when one is due: as many a second as was asked for. One that's only a little faster is taken whole: leaving one out now and then is a stutter)
		{
			nextAt = std::max (nextAt + 1.0 / fps, shownThen - 1.0 / fps); due = std::max (sent + 90, (int64_t)std::llround (shownThen * 90000)); if (sent > 0 && gap > 1.6 / fps && gap < 5) skipped = std::max<int64_t> (0, std::min (all - cameAt, (int64_t)(gap * fps + 0.25)) - 1); cameAt = all;
			const auto slow = stage.slow (); const double before = std::exchange (wasThen, shownThen), wait = before > 0 ? shownThen - before : 0; if (wait > 0 && wait < 20)
			{
				if (gaps.size () < 20000) gaps.push_back ((float)wait); if (usual > 0 && wait > std::max (0.028, usual * 1.9))
				{
					hitched++; const std::pair<const wchar_t*, double> what[] = {{L"asking Windows", slow[Grab::ASKING]}, {L"taking it", slow[Grab::TAKING]}, {L"letting go of it", slow[Grab::LETTING]}, {L"the pointer", slow[Grab::POINTER]}, {L"waking up", overslept}, {L"the rest of Nabbed", worked}}; const auto w = *std::max_element (std::begin (what), std::end (what), [] (const auto& a, const auto& b) { return a.second < b.second; });
					std::lock_guard l (lock); hitches.push_back ({roll && roll->file ? shownThen - (double)roll->file->from / 90000 : -1, wait, (int)skipped, w.second > wait * 0.4 ? w.first : skipped ? L"Windows" : L"the game", w.second}); if (hitches.size () > 400) hitches.erase (hitches.begin ());
				}
				usual = usual > 0 ? usual + (std::min (wait, usual * 3) - usual) * 0.03 : wait;
			}
			overslept = worked = 0;
		}
		else if (u - (double)sent / 90000 > 0.1) due = std::max (sent + 4500, (int64_t)((u - 0.15) * 90000)); // (nothing moves: the same again now and then)
		else if (got) nap (0.0005); // (one that's left out, and the next isn't there yet)
	}
	else
	{
		int64_t n = (int64_t)(nabbed::now () * fps); if (startedAt != fps) { startedAt = fps; last = n - 1; cameAt = 0; }
		if (n <= last) { nap ((double)(last + 1) / fps - nabbed::now ()); n = (int64_t)(nabbed::now () * fps); if (n <= last) return; }
		skipped = last < 0 ? 0 : n - last - 1; last = n; due = std::max (sent + 90, n * 90000 / fps);
	}
	const double t0 = nabbed::now (); if (due >= 0 || !pack) { stage.draw (g, have.pointer); frames++; }
	if (pack)
	{
		bool full = false; { std::lock_guard l (lock); if (roll && (!roll->file || roll->back)) pack->key (); }
		const bool same = due >= 0 && !stage.news () && pack->behind () * fps > 3 && due - sent < 22500; if (same) { spared++; std::lock_guard l (lock); st.missed++; } // (when the card has more to do than it can, there's only room for what's new)
		else if (due >= 0) { const bool late_ = due - keyAt > 90000 + 180000 / fps; if (late_) pack->key (); full = !pack->giveAt (stage.picture (), due); if (!full) { sent = due; if (++packs >= fps || late_) { packs = 0; keyAt = due; } } } // (one a second that can start a clip, however few get through)
		lostNow += skipped + full + same;
		auto ready = pack->take (); std::lock_guard l (lock); st.missed += skipped + full; st.all += skipped + (due >= 0); late += skipped; most = std::max (most, pack->behind ()); for (const auto& p : ready) packed (p); if (!speak && ears) settle (nabbed::now ());
		if (roll && roll->file && roll->file->failed ()) { roll->end = 0.001; rolling = false; } if (!asks.empty () && nabbed::now () - asks.front ().at > 3) settle (nabbed::now ()); // (no sound to wait for)
		if (roll && roll->end && nabbed::now () - roll->end > 2) settle (nabbed::now ());
	}
	if (again.exchange (false) && pack) end (true);
	if (pack && pack->broken ()) { if (out.log) out.log (L"stopped: " + pack->name + L", " + pack->why); if (!pack->again && (!pack->worked () || ++broke > 3)) { skip++; broke = 0; } end (true); } // (once more if it did work, and then the next way of doing it)
	const double took = nabbed::now () - t0; worked = std::max (worked, took); slowest = std::max (slowest, took); packedFrames += due >= 0;
	const bool playing = g && GetForegroundWindow () == g.h; if (pack && nabbed::now () - logAt >= 30) line (seen, playing);
	{
		std::vector<Copy> todo; { std::lock_guard l (lock); todo = std::exchange (copies, {}); where = stage.places; st.empty = stage.empty; st.w = stage.w; st.h = stage.h; if (t - fpsAt >= 1) { st.fps = following ? std::max (0, fps - (int)lostNow) : (int)std::lround (frames / (t - fpsAt)); lostNow = 0; frames = 0; fpsAt = t; } if (roll && roll->file && !*roll->look && nabbed::now () - roll->asked > 1.5) *roll->look = stage.copy (640); for (auto& q : todo) { *q.to = stage.copy (q.w ? q.w : stage.w); SetEvent (q.done); } }
	}
	if (seen && (!pack || nabbed::now () - shownWhen > 0.03)) { shownWhen = nabbed::now (); show (); preview = std::max (preview, nabbed::now () - shownWhen); } // (30 a second is plenty for looking)
	std::vector<std::unique_ptr<Writer>> gone; { std::lock_guard l (lock); if (writing.size () > 6) { gone.push_back (std::move (writing.front ())); writing.erase (writing.begin ()); } }
}
void Engine::show () // the preview gets a copy, and draws it when it can
{
	HWND v; std::optional<Area> m; { std::lock_guard l (lock); v = at; if (const auto i = stage.places.find (chosen); i != stage.places.end ()) m = i->second; } if (!v) return; if (look && (look->w != stage.w || look->h != stage.h)) look.reset ();
	if (!look) { if (nabbed::now () < lookAt) return; lookAt = nabbed::now () + 1; look = Preview::make (stage.dev.p, stage.w, stage.h); if (!look) return; } look->offer (stage.ctx.p, stage.picture (), v, m);
}
} // namespace nabbed
