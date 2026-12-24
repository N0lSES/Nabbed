#include "clip.h"
#include "image.h"
#include "store.h"
#include <cstdio>
#include <mfapi.h>
#include <mferror.h>
#include <strmif.h>

using namespace nabbed;
static int bad = 0, count = 0;
#define IS(x) do { count++; if (!(x)) { bad++; printf ("NOT SO, line %d: %s\n", __LINE__, #x); } } while (0)
static fs::path dir;

static void names ()
{
	IS (channelOf (L"C:\\x\\Discord.exe") == CHAT); IS (channelOf (L"Spotify.exe") == MUSIC); IS (channelOf (L"nabbit.EXE") == MUSIC); IS (channelOf (L"doom.exe") == GAME); IS (channelOf (L"") == GAME);
	const std::wstring s = L"D:\\SteamLibrary\\steamapps\\common\\Hollow Keep\\bin\\hk.exe"; IS (looksLikeGame (s)); IS (gameName (s, L"UnrealWindow", L"Boot") == L"Hollow Keep"); IS (!looksLikeGame (L"C:\\Program Files (x86)\\Steam\\steam.exe")); IS (!looksLikeGame (L"C:\\Program Files (x86)\\Epic Games\\Launcher\\Portal\\Binaries\\Win64\\EpicGamesLauncher.exe")); IS (!looksLikeGame (L"D:\\steamapps\\common\\wallpaper_engine\\x.exe"));
	IS (gameName (L"C:\\Games\\moss.exe", L"Mossfall", L"") == L"Mossfall"); IS (gameName (L"C:\\Games\\moss.exe", L"", L"") == L"moss"); IS (gameName (L"C:\\Games\\moss.exe", L"", L"Mossfall 2") == L"Mossfall 2");
	IS (safeName (L"Half: Life? 2...") == L"Half Life 2"); IS (safeName (L"") == L"Clips"); IS (safeName (L"CON") == L"Clips"); IS (keysName ({VK_F10, MOD_ALT}) == L"Alt + F10"); IS (keysName ({}) == L"Not set");
	const auto a = fitInside ({0, 0, 1, 1}, 4.0 / 3, 16.0 / 9); IS (std::abs (a.w - 0.75) < 1e-9 && a.h == 1 && std::abs (a.x - 0.125) < 1e-9); const auto b = fitInside ({0.5, 0.5, 0.5, 0.5}, 32.0 / 9, 16.0 / 9); IS (b.w == 0.5 && std::abs (b.h - 0.25) < 1e-9 && std::abs (b.y - 0.625) < 1e-9);
	Pool p; std::vector<int16_t> d (200, 16384); p.add (10, d.data (), 100); p.add (60, d.data (), 100); std::vector<float> o (400); p.take (0, o.data (), 200); IS (o[18] == 0 && o[20] == 0.5f && o[140] == 1 && o[320] == 0); p.add (100, d.data (), 100); p.take (200, o.data (), 200); IS (o[0] == 0);
}
static void holding ()
{
	Held h; h.keep = 5; const auto d = std::make_shared<Bytes> (100); h.add ({d, 1, 0, true}); IS (h.size () == 0);
	for (int i = 0; i < 1200; i++) { h.add ({d, 0, i * 1500, i % 60 == 0}); if (i % 2) h.add ({d, 1, std::max<int64_t> (0, i * 800 - 9600), true}); }
	IS (h.seconds () >= 4.98 && h.seconds () <= 5); IS (h.size () <= 100 * (6 * 60 * 3 / 2 + 40)); const auto v = h.last (2, 1200 * 1500); int64_t first = -1, sound = -1; for (const auto& p : v) { if (!p.track && first < 0) first = p.at; if (p.track && sound < 0) sound = p.at; } IS (v.size () && first % 90000 == 0 && first == 17 * 90000 + 90000); IS (std::abs (sound * 90000 / 48000 - first) <= 3000);
	h.clear (); IS (h.seconds () == 0 && h.last (5, 1).empty ()); IS (bitsFor (1920, 1080, 60, 1) > 19e6 && bitsFor (1920, 1080, 60, 1) < 21e6);
}
static void making ()
{
	const auto a = planFor (1920, 1080, 60, 30, 10, 2e7); IS (a.bitrate < 2700000 && a.bitrate > 2000000 && a.fps == 30 && !(a.w % 2)); const auto b = planFor (1920, 1080, 60, 10, 0, 2e7); IS (b.w == 1920 && b.fps == 60 && b.bitrate == 20000000);
	IS ((cutOf (1920, 1080, Cut::tall, 0.5) == Box {656, 0, 606, 1080})); IS ((cutOf (1920, 1080, Cut::square, 0) == Box {0, 0, 1080, 1080})); IS (cutOf (1920, 1080, Cut::tall, 1).right () <= 1920); IS ((cutOf (1920, 1080, Cut::wide, 0.1) == Box {0, 0, 1920, 1080}));
	std::vector<uint8_t> y (320 * 180, 80), c (320 * 90), o; for (size_t i = 0; i < c.size (); i++) c[i] = i % 2 ? 200 : 60; scaleNv12 (y.data (), c.data (), 320, {20, 10, 200, 160}, 90, 70, o); bool flat = o.size () == 90 * 70 * 3 / 2; for (size_t i = 0; i < o.size (); i++) flat = flat && o[i] == (i < 6300 ? 80 : i % 2 ? 200 : 60); IS (flat);
	for (int r = 0; r < 180; r++) for (int x = 0; x < 320; x++) y[(size_t)r * 320 + x] = (uint8_t)(x / 2 + 20); scaleNv12 (y.data (), c.data (), 320, {0, 0, 320, 180}, 640, 360, o); bool ramp = true; for (int x = 8; x < 632; x++) ramp = ramp && std::abs (o[(size_t)100 * 640 + x] - (x / 4.0 + 19.6)) < 1.6; IS (ramp);
}
static void keeping ()
{
	std::error_code no; const fs::path d = dir / L"store", h = dir / L"films"; fs::create_directories (h / L"Moss", no); writeFile (h / L"Moss" / L"old.mp4", {1, 2, 3}); { const HANDLE f = CreateFileW ((h / L"Moss" / L"old.mp4").c_str (), GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr); FILETIME t {0, 0x01D80000}; SetFileTime (f, nullptr, nullptr, &t); CloseHandle (f); }
	{
		Store s (d, h); IS (s.set.scenes.size () == 3 && s.set.scenes[0].has[0].kind == "game"); s.set.seconds = 60; s.set.loud[MIC] = 0.5f; s.set.scenes[1].has.push_back ({"c", "camera", "id", "Cam", 0.7, 0.7, 0.25, 0.25, false}); s.keep (); s.look (); IS (s.all ().size () == 1 && s.all ()[0].game == "Moss" && s.all ()[0].name == "old");
		const fs::path p = s.place (L"A/B: c"); IS (p.parent_path ().filename () == L"A B c"); fs::create_directories (p.parent_path (), no); writeFile (p, std::vector<uint8_t> (1000)); Clip c; c.file = p.wstring (); c.name = "x"; c.game = "A B c"; c.marks = {1.5}; c.sounds = {"Everything", "Mic"}; c.length = 3; s.add (c); IS (!fs::path (s.all ()[0].file).is_absolute () && s.all ()[0].size == 1000); IS (s.place (L"A/B: c") != p);
		Clip t; t.file = (h / Store::TEMP / L"q.mp4").wstring (); writeFile (t.file, {1}); t.until = Store::clock () + 60; s.add (t); IS (!s.expire (Store::clock ())); IS (s.expire (Store::clock () + 61)); IS (!fs::exists (h / Store::TEMP / L"q.mp4", no)); IS (s.over ().empty ());
	}
	Store s (d, h); IS (s.set.seconds == 60 && s.set.loud[MIC] == 0.5f && s.set.scenes[1].has.size () == 2 && s.set.scenes[1].has[1].x == 0.7 && !s.set.scenes[1].has[1].shown); IS (s.all ().size () == 2 && s.all ()[0].marks.size () == 1 && s.all ()[0].sounds.size () == 2); IS (s.set.config ().seconds == 120); s.set.twice = false; IS (s.set.config ().seconds == 60); s.set.twice = true; { Settings o; o.fromJson (json::parse (R"({"keys":{"save":[121,1],"save2":[120,1],"record":[82,1],"mark":[77,1]}})")); IS ((o.keys[SAVE] == Keys {VK_F9, MOD_ALT} && !o.keys[SAVE2].vk && o.keys[RECORD] == Keys {VK_F10, MOD_ALT} && o.keys[MARK] == Keys {VK_F11, MOD_ALT})); o.fromJson (json::parse (R"({"keys":{"save":[121,1],"save2":[120,1],"record":[82,2],"mark":[77,1]}})")); IS (o.keys[SAVE].vk == VK_F10); } s.set.fromJson (json::parse (R"({"seconds":7,"fps":"x","keys":{"save":[1]},"scenes":[{"name":"a","has":[{"id":"1","kind":"bad"}]}],"scene":9})")); IS (s.set.seconds == 60 && s.set.scenes.size () == 1 && s.set.scene == 0);
}

// ---------- Really recording ----------
static Com<ID3D11Texture2D> painted (Stage& s, int k) // a white square on grey that moves along
{
	Image i (s.w, s.h, 0xFF606060); for (int y = 100; y < 160; y++) for (int x = k * 4; x < k * 4 + 60; x++) if (x < i.w) i.at (x, y) = 0xFFFFFFFF; for (int y = 200; y < 260; y++) for (int x = 40; x < 100; x++) i.at (x, y) = 0xFFE02010; D3D11_TEXTURE2D_DESC d {}; d.Width = (UINT)i.w; d.Height = (UINT)i.h; d.MipLevels = d.ArraySize = 1; d.Format = DXGI_FORMAT_B8G8R8A8_UNORM; d.SampleDesc.Count = 1; d.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET; const D3D11_SUBRESOURCE_DATA q {i.px.data (), (UINT)i.w * 4, 0}; Com<ID3D11Texture2D> t; s.dev->CreateTexture2D (&d, &q, t.put ()); return t;
}
static int whiteAt (const Image& i, int y) { for (int x = 0; x < i.w; x++) if ((i.at (x, y) & 255) > 200) return x; return -1; }
static bool near_ (uint32_t p, uint32_t q, int by) { for (int k = 0; k < 24; k += 8) if (std::abs ((int)((p >> k) & 255) - (int)((q >> k) & 255)) > by) return false; return true; }
// A graphics card's encoder, or something that behaves like one: Windows' own, behind the way cards answer. It only takes and
// gives when it has said so, and the first thing it says is that its format has changed.
struct Cardlike final : IMFTransform, IMFMediaEventGenerator
{
	std::atomic<ULONG> refs {1}; Com<IMFTransform> in; Com<IMFMediaEventQueue> q; Com<IMFAttributes> at; int may = 0, has = 0; bool told = false; std::deque<Com<IMFSample>> ready; DWORD size = 0;
	explicit Cardlike (IMFTransform* t) { t->AddRef (); in.p = t; MFCreateEventQueue (q.put ()); MFCreateAttributes (at.put (), 4); at->SetUINT32 (MF_TRANSFORM_ASYNC, TRUE); } ~Cardlike () { q->Shutdown (); }
	void say (MediaEventType k) { q->QueueEventParamVar (k, GUID_NULL, S_OK, nullptr); (k == METransformNeedInput ? may : has)++; }
	HRESULT STDMETHODCALLTYPE QueryInterface (REFIID id, void** o) override { if (id == __uuidof (IUnknown) || id == __uuidof (IMFTransform)) *o = (IMFTransform*)this; else if (id == __uuidof (IMFMediaEventGenerator)) *o = (IMFMediaEventGenerator*)this; else if (id == __uuidof (ICodecAPI)) return in->QueryInterface (id, o); else { *o = nullptr; return E_NOINTERFACE; } AddRef (); return S_OK; }
	ULONG STDMETHODCALLTYPE AddRef () override { return ++refs; } ULONG STDMETHODCALLTYPE Release () override { const ULONG n = --refs; if (!n) delete this; return n; }
	HRESULT STDMETHODCALLTYPE GetEvent (DWORD f, IMFMediaEvent** e) override { return q->GetEvent (f, e); } HRESULT STDMETHODCALLTYPE BeginGetEvent (IMFAsyncCallback* c, IUnknown* s) override { return q->BeginGetEvent (c, s); } HRESULT STDMETHODCALLTYPE EndGetEvent (IMFAsyncResult* r, IMFMediaEvent** e) override { return q->EndGetEvent (r, e); } HRESULT STDMETHODCALLTYPE QueueEvent (MediaEventType t, REFGUID g, HRESULT h, const PROPVARIANT* v) override { return q->QueueEventParamVar (t, g, h, v); }
	HRESULT STDMETHODCALLTYPE GetStreamLimits (DWORD* a, DWORD* b, DWORD* c, DWORD* d) override { return in->GetStreamLimits (a, b, c, d); } HRESULT STDMETHODCALLTYPE GetStreamCount (DWORD* a, DWORD* b) override { return in->GetStreamCount (a, b); } HRESULT STDMETHODCALLTYPE GetStreamIDs (DWORD a, DWORD* b, DWORD c, DWORD* d) override { return in->GetStreamIDs (a, b, c, d); } HRESULT STDMETHODCALLTYPE GetInputStreamInfo (DWORD a, MFT_INPUT_STREAM_INFO* b) override { return in->GetInputStreamInfo (a, b); }
	HRESULT STDMETHODCALLTYPE GetOutputStreamInfo (DWORD a, MFT_OUTPUT_STREAM_INFO* b) override { const HRESULT h = in->GetOutputStreamInfo (a, b); size = b->cbSize; b->dwFlags |= MFT_OUTPUT_STREAM_PROVIDES_SAMPLES; return h; }
	HRESULT STDMETHODCALLTYPE GetAttributes (IMFAttributes** a) override { at->AddRef (); *a = at.p; return S_OK; } HRESULT STDMETHODCALLTYPE GetInputStreamAttributes (DWORD, IMFAttributes**) override { return E_NOTIMPL; } HRESULT STDMETHODCALLTYPE GetOutputStreamAttributes (DWORD, IMFAttributes**) override { return E_NOTIMPL; } HRESULT STDMETHODCALLTYPE DeleteInputStream (DWORD) override { return E_NOTIMPL; } HRESULT STDMETHODCALLTYPE AddInputStreams (DWORD, DWORD*) override { return E_NOTIMPL; }
	HRESULT STDMETHODCALLTYPE GetInputAvailableType (DWORD a, DWORD b, IMFMediaType** c) override { return in->GetInputAvailableType (a, b, c); } HRESULT STDMETHODCALLTYPE GetOutputAvailableType (DWORD a, DWORD b, IMFMediaType** c) override { return b ? MF_E_NO_MORE_TYPES : in->GetOutputCurrentType (a, c); } HRESULT STDMETHODCALLTYPE SetInputType (DWORD a, IMFMediaType* b, DWORD c) override { return in->SetInputType (a, b, c); } HRESULT STDMETHODCALLTYPE SetOutputType (DWORD a, IMFMediaType* b, DWORD c) override { return told ? S_OK : in->SetOutputType (a, b, c); }
	HRESULT STDMETHODCALLTYPE GetInputCurrentType (DWORD a, IMFMediaType** b) override { return in->GetInputCurrentType (a, b); } HRESULT STDMETHODCALLTYPE GetOutputCurrentType (DWORD a, IMFMediaType** b) override { return in->GetOutputCurrentType (a, b); } HRESULT STDMETHODCALLTYPE GetInputStatus (DWORD, DWORD*) override { return E_NOTIMPL; } HRESULT STDMETHODCALLTYPE GetOutputStatus (DWORD*) override { return E_NOTIMPL; } HRESULT STDMETHODCALLTYPE SetOutputBounds (LONGLONG, LONGLONG) override { return E_NOTIMPL; } HRESULT STDMETHODCALLTYPE ProcessEvent (DWORD, IMFMediaEvent*) override { return E_NOTIMPL; }
	HRESULT STDMETHODCALLTYPE ProcessMessage (MFT_MESSAGE_TYPE m, ULONG_PTR p) override { const HRESULT h = in->ProcessMessage (m, p); if (m == MFT_MESSAGE_NOTIFY_START_OF_STREAM) { say (METransformNeedInput); say (METransformNeedInput); } return h; }
	HRESULT STDMETHODCALLTYPE ProcessInput (DWORD a, IMFSample* s, DWORD f) override
	{
		if (!may) return MF_E_NOTACCEPTING; may--; const HRESULT h = in->ProcessInput (a, s, f); if (FAILED (h)) return h;
		for (;;) { Com<IMFSample> o; Com<IMFMediaBuffer> b; MFCreateSample (o.put ()); MFCreateMemoryBuffer (std::max<DWORD> (size, 640 * 360 * 2), b.put ()); o->AddBuffer (b.p); MFT_OUTPUT_DATA_BUFFER d {}; d.pSample = o.p; DWORD st = 0; if (FAILED (in->ProcessOutput (0, 1, &d, &st))) break; if (!told && ready.empty ()) say (METransformHaveOutput); ready.push_back (o); say (METransformHaveOutput); } say (METransformNeedInput); return S_OK;
	}
	HRESULT STDMETHODCALLTYPE ProcessOutput (DWORD, DWORD, MFT_OUTPUT_DATA_BUFFER* b, DWORD*) override { if (!has) return E_UNEXPECTED; has--; if (!told) { told = true; b->dwStatus = MFT_OUTPUT_DATA_BUFFER_FORMAT_CHANGE; return MF_E_TRANSFORM_STREAM_CHANGE; } if (ready.empty ()) return E_UNEXPECTED; b->pSample = ready.front ().p; b->pSample->AddRef (); ready.pop_front (); return S_OK; }
};
static void cardlike ()
{
	Stage s; if (!s.start (640, 360)) return; IMFActivate** a = nullptr; UINT32 n = 0; const MFT_REGISTER_TYPE_INFO o {MFMediaType_Video, MFVideoFormat_H264}; if (FAILED (MFTEnumEx (MFT_CATEGORY_VIDEO_ENCODER, MFT_ENUM_FLAG_SYNCMFT, nullptr, &o, &a, &n)) || !n) return; Com<IMFTransform> t; a[0]->ActivateObject (__uuidof (IMFTransform), t.out ()); if (!t) return; Com<IMFTransform> c; c.p = new Cardlike (t.p); auto e = Pack::with (s.dev.p, {640, 360, 30, 4000000}, c.p); IS (e != nullptr); if (!e) return; std::vector<Packet> v;
	for (int i = 0; i < 60; i++) { const auto p = painted (s, i); IS (e->give (p.p, i)); for (auto& x : e->take ()) v.push_back (x); } for (auto& x : e->take ()) v.push_back (x); printf ("one like a card's: %zu of 60 came out, the first at %lld%s. %s\n", v.size (), v.empty () ? -1LL : (long long)v[0].at, !v.empty () && v[0].key ? ", complete" : "", utf8 (e->why).c_str ()); IS (v.size () >= 55 && !e->broken () && v[0].key && v[0].at == 0);
}
static bool packing ()
{
	Stage s; if (!s.start (640, 360)) { printf ("no graphics at all\n"); IS (false); return false; } printf ("graphics: %s\n", s.warp ? "by the processor" : "a card"); auto e = Pack::make (s.dev.p, {640, 360, 30, 4000000}); if (!e) { printf ("this Windows can't make videos: the rest is left out\n"); return false; } printf ("packed by: %s%s\n", utf8 (e->name).c_str (), e->card ? " (card)" : "");
	std::vector<Packet> v, a[2]; for (int i = 0; i < 90; i++) { const auto t = painted (s, i); for (int k = 0; !e->give (t.p, 300 + i) && k < 100; k++) { for (auto& p : e->take ()) v.push_back (p); Sleep (5); } for (auto& p : e->take ()) v.push_back (p); } for (int i = 0; i < 50 && v.size () < 85; i++) { Sleep (10); for (auto& p : e->take ()) v.push_back (p); }
	IS (v.size () >= 80); IS (!v.empty () && v[0].key && v[0].at == 900000); int keys = 0; for (const auto& p : v) keys += p.key; IS (keys >= 3 && keys < 20); IS (e->sps.size () > 4 && e->pps.size () > 2); IS (!e->broken ()); if (v.empty ()) return false;
	for (int k = 0; k < 2; k++) { auto o = Voice::make (); IS (o != nullptr); if (!o) return false; int64_t at = 0; for (int b = 0; b < 141; b++) { int16_t d[2048]; for (int i = 0; i < 1024; i++) { const int n = b * 1024 + i; const bool on = n >= 48000 * (1 + k) && n < 48000 * (1 + k) + 9600; d[i * 2] = d[i * 2 + 1] = (int16_t)(on ? 16000 * std::sin (n * 0.13) : 0); } for (auto& x : o->give (d, 1024)) { a[k].push_back ({std::make_shared<Bytes> (std::move (x)), k + 1, at, true}); at += 1024; } } }
	Shape z; z.w = 640; z.h = 360; z.fps = 30; z.sps = e->sps; z.pps = e->pps; z.sounds = {"Everything", "Game", "Mic"}; const fs::path f = dir / L"made.mp4"; Mp4 m; IS (m.open (_wfopen (f.c_str (), L"wb"), z)); for (auto p : v) { p.at -= 900000; IS (m.add (p)); } for (int k = 0; k < 2; k++) for (const auto& p : a[k]) if (p.at >= 0) { m.add (p); if (!k) { auto q = p; q.track = 3; m.add (q); } } IS (m.finish ());
	const auto c = clipInfo (f); printf ("made: %d x %d, %d fps, %d sounds, %.2f s\n", c.w, c.h, c.fps, c.sounds, c.length); IS (c.w == 640 && c.h == 360 && c.fps == 30 && c.sounds == 3 && std::abs (c.length - 3) < 0.25);
	const Image i = frameAt (f, 1); const int x = whiteAt (i, 130); printf ("the square at 1 s: %d\n", x); IS (i.w == 640 && std::abs (x - 120) <= 4); IS (i && near_ (i.at (500, 300), 0x606060, 5)); IS (i && near_ (i.at (70, 230), 0xE02010, 12));
	for (int k = 0; k < 2; k++) { const auto q = soundOf (f, k, 0, 2.9); int at = -1; for (size_t n = 0; n < q.size () / 2; n++) if (std::abs ((int)q[n * 2]) > 5000) { at = (int)n; break; } printf ("sound %d starts %.1f ms from where it should\n", k, (at - 48000 * (1 + k)) / 48.0); IS (std::abs (at - 48000 * (1 + k)) < 400); }
	const auto loudest = [] (const std::vector<int16_t>& q) { int t = 0; for (const auto n : q) t = std::max (t, std::abs ((int)n)); return t; };
	{ std::atomic<float> part {0}; std::atomic<bool> stop {false}; std::wstring why; Make k; k.parts = {{f, 0.5, 2.5}}; k.to = dir / L"tall.mp4"; k.cut = Cut::tall; k.centre = 0.2; k.loud = {1, 0}; IS (make (k, part, stop, why)); const auto q = clipInfo (k.to); printf ("tall: %d x %d, %.2f s, %d sounds. %s\n", q.w, q.h, q.length, q.sounds, utf8 (why).c_str ()); IS (q.h == 360 && q.w == 202 && std::abs (q.length - 2) < 0.12 && q.sounds == 1); IS (part > 0.99f); const Image j = frameAt (k.to, 0.5); const int at = whiteAt (j, 130), want = 120 - cutOf (640, 360, Cut::tall, 0.2).x; printf ("in the tall one: %d, should be %d\n", at, want); IS (std::abs (at - want) <= 4); IS (loudest (soundOf (k.to, 0, 0.4, 0.8)) < 300); IS (loudest (soundOf (k.to, 0, 1.45, 1.75)) > 10000);
	  Make two; two.parts = {{f, 0, 1}, {f, 2, 3}}; two.to = dir / L"two.mp4"; two.most = 0.2; IS (make (two, part, stop, why)); const auto r = clipInfo (two.to); std::error_code no; printf ("joined: %d x %d, %.2f s, %d bytes\n", r.w, r.h, r.length, (int)fs::file_size (two.to, no)); IS (std::abs (r.length - 2) < 0.15 && fs::file_size (two.to, no) <= 200000); const Image g = frameAt (two.to, 1.5); if (g) printf ("in the second part: %d of %d\n", whiteAt (g, 130 * g.h / 360) * 640 / g.w, 300); IS (g && std::abs (whiteAt (g, 130 * g.h / 360) * 640 / g.w - 300) <= 8);
	  Make same; same.parts = {{f}}; same.to = dir / L"same.mp4"; IS (make (same, part, stop, why)); IS (readFile (same.to) == readFile (f)); IS (splitSound (f, dir / L"split", stop)); IS (fs::file_size (dir / L"split" / L"2.wav", no) > 500000 && !fs::exists (dir / L"split" / L"0.wav", no)); }
	return true;
}
static void engine ()
{
	{ Stage s; IS (s.start (640, 360)); const auto all = screens (); IS (!all.empty ()); if (!all.empty ()) { const auto g = winGrab (s.dev.p, nullptr, all[0].h, true); printf ("Windows' own way of seeing a screen: %s\n", g ? "yes" : "no"); if (g) { bool saw = false; for (int i = 0; i < 100 && !saw; i++) { saw = g->look (); Sleep (10); } IS (saw && g->w == all[0].box.w && g->h == all[0].box.h); } } }
	std::mutex lock; std::vector<Kept> got; Engine e ({[&] (Kept k) { std::lock_guard l (lock); got.push_back (std::move (k)); }, nullptr, nullptr, nullptr}); Config c; c.h = 720; c.fps = 30; c.onlyGames = false; c.seconds = 3; e.set (c); e.scene ({"x", {{"a", "words", "HELLO", "", 0.2, 0.3, 0.6, 0.4}, {"b", "screen", "", ""}}}); const auto wait = [&] (size_t n) { for (int i = 0; i < 800; i++) { { std::lock_guard l (lock); if (got.size () >= n) return true; } Sleep (10); } return false; };
	Sleep (6000); auto s = e.status (); printf ("holding %.1f s, %d fps, %lld missed, %.1f MB, %s, %d x %d\n", s.held, s.fps, (long long)s.missed, s.memory / 1e6, utf8 (s.encoder).c_str (), s.w, s.h); IS (s.on && s.held > 2.5 && s.h == 720); for (int i = 0; i < 4; i++) if (e.sound ().level (i) > 0) printf ("something's heard on %s\n", CHANNEL[i]);
	const Image i = e.shot (); IS (i.w == s.w && i.h == 720); writeFile (dir / L"shot.png", encode (i, Kind::png)); IS (e.places ().size () == 2); e.mark (); Sleep (300); IS (e.save (2, dir / L"clip.mp4")); IS (wait (1)); if (got.empty ()) return;
	const auto k = got[0]; const auto q = clipInfo (k.file); printf ("saved %.2f s (%.2f read back), %d sounds, %zu marks. %s\n", k.length, q.length, q.sounds, k.marks.size (), utf8 (k.problem).c_str ()); IS (k.ok && !k.whole && k.length >= 1.9 && k.length < 3.4 && std::abs (q.length - k.length) < 0.2 && q.sounds == 5 && k.marks.size () == 1 && k.look.w == 640); IS (frameAt (k.file, 0.5).h == 720);
	IS (e.record (dir / L"roll.mp4")); Sleep (1500); e.mark (); IS (e.recording () && e.status ().recorded > 0.5); c.fps = 60; e.set (c); Sleep (1500); e.stop (); IS (wait (2)); if (got.size () < 2) return; const auto r = got[1]; printf ("recorded %.2f s, %zu marks, look %d. %s\n", r.length, r.marks.size (), r.look.w, utf8 (r.problem).c_str ()); IS (r.ok && r.whole && r.length > 2.2 && r.length < 3.6 && r.marks.size () == 1 && r.marks[0] > 0.8 && r.marks[0] < 2 && r.look.w == 640); IS (clipInfo (r.file).fps <= 30);
	Sleep (3000); s = e.status (); printf ("now %d fps, %.1f s held\n", s.fps, s.held); IS (s.on && s.held > 1); c.hold = false; e.set (c); Sleep (500); IS (!e.status ().on && !e.save (2, dir / L"no.mp4"));
}
int wmain ()
{
	setvbuf (stdout, nullptr, _IONBF, 0); CoInitializeEx (nullptr, COINIT_MULTITHREADED); wchar_t t[MAX_PATH]; GetTempPathW (MAX_PATH, t); dir = fs::path (t) / (L"nabbed-tests-" + std::to_wstring (GetTickCount64 ())); std::error_code no; fs::create_directories (dir, no);
	names (); holding (); making (); keeping (); if (packing ()) { cardlike (); engine (); } printf ("%d checks, %d not so\n", count, bad); if (const wchar_t* k = _wgetenv (L"NABBED_KEEP")) { fs::create_directories (k, no); for (const auto* f : {L"made.mp4", L"tall.mp4", L"clip.mp4", L"roll.mp4", L"shot.png"}) fs::copy_file (dir / f, fs::path (k) / f, fs::copy_options::overwrite_existing, no); } fs::remove_all (dir, no); return bad ? 1 : 0;
}
