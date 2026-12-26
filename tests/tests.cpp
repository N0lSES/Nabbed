#include "clip.h"
#include "image.h"
#include "store.h"
#include <cstdio>
#include <mfapi.h>
#include <mferror.h>
#include <strmif.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include "../third_party/nvEncodeAPI.h"

using namespace nabbed;
static int bad = 0, count = 0;
#define IS(x) do { count++; if (!(x)) { bad++; printf ("NOT SO, line %d: %s\n", __LINE__, #x); } } while (0)
static fs::path dir;

static void names ()
{
	IS (channelOf (L"C:\\x\\Discord.exe") == CHAT); IS (channelOf (L"Spotify.exe") == MUSIC); IS (channelOf (L"nabbit.EXE") == MUSIC); IS (channelOf (L"doom.exe") == DESKTOP); IS (channelOf (L"") == DESKTOP);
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
		Store s (d, h); IS (s.set.scenes.size () == 3 && s.set.scenes[0].has[0].kind == "screen"); s.set.seconds = 60; s.set.loud[MIC] = 0.5f; s.set.scenes[1].has.push_back ({"c", "camera", "id", "Cam", 0.7, 0.7, 0.25, 0.25, false, true, 0.1, 0.2, 0, 0.3}); s.keep (); s.look (); IS (s.all ().size () == 1 && s.all ()[0].game == "Moss" && s.all ()[0].name == "old");
		const fs::path p = s.place (L"A/B: c"); IS (p.parent_path ().filename () == L"A B c"); fs::create_directories (p.parent_path (), no); writeFile (p, std::vector<uint8_t> (1000)); Clip c; c.file = p.wstring (); c.name = "x"; c.game = "A B c"; c.marks = {1.5}; c.sounds = {"Everything", "Mic"}; c.length = 3; s.add (c); IS (!fs::path (s.all ()[0].file).is_absolute () && s.all ()[0].size == 1000); IS (s.place (L"A/B: c") != p);
		Clip t; t.file = (h / Store::TEMP / L"q.mp4").wstring (); writeFile (t.file, {1}); t.until = Store::clock () + 60; s.add (t); IS (!s.expire (Store::clock ())); IS (s.expire (Store::clock () + 61)); IS (!fs::exists (h / Store::TEMP / L"q.mp4", no)); IS (s.over ().empty ());
	}
	Store s (d, h); IS (s.set.seconds == 60 && s.set.loud[MIC] == 0.5f && s.set.scenes[1].has.size () == 2 && s.set.scenes[1].has[1].x == 0.7 && !s.set.scenes[1].has[1].shown && s.set.scenes[1].has[1].locked && s.set.scenes[1].has[1].bottom == 0.3); { Settings o; o.fromJson (json::parse (R"({"sounds":{"Game":{"loud":0.25}}})")); IS (o.loud[DESKTOP] == 0.25f); } IS (s.all ().size () == 2 && s.all ()[0].marks.size () == 1 && s.all ()[0].sounds.size () == 2); IS (s.set.config ().seconds == 120); s.set.twice = false; IS (s.set.config ().seconds == 60); s.set.twice = true; { Settings o; o.fromJson (json::parse (R"({"keys":{"save":[121,1],"save2":[120,1],"record":[82,1],"mark":[77,1]}})")); IS ((o.keys[SAVE] == Keys {VK_F9, MOD_ALT} && !o.keys[SAVE2].vk && o.keys[RECORD] == Keys {VK_F10, MOD_ALT} && o.keys[MARK] == Keys {VK_F11, MOD_ALT})); o.fromJson (json::parse (R"({"keys":{"save":[121,1],"save2":[120,1],"record":[82,2],"mark":[77,1]}})")); IS (o.keys[SAVE].vk == VK_F10); } s.set.fromJson (json::parse (R"({"seconds":7,"fps":"x","keys":{"save":[1]},"scenes":[{"name":"a","has":[{"id":"1","kind":"bad"}]}],"scene":9})")); IS (s.set.seconds == 60 && s.set.scenes.size () == 1 && s.set.scene == 0);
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
	std::atomic<ULONG> refs {1}; Com<IMFTransform> in; Com<IMFMediaEventQueue> q; Com<IMFAttributes> at; int may = 0, has = 0; bool told = false; std::deque<Com<IMFSample>> ready; DWORD size = 0; bool uneven = false; std::mutex m; std::deque<Com<IMFSample>> todo; std::atomic<bool> quit {false}; std::thread worker;
	void work () { CoInitializeEx (nullptr, COINIT_MULTITHREADED); for (int i = 0; !quit;) { Com<IMFSample> s; { std::lock_guard l (m); if (!todo.empty ()) { s = todo.front (); todo.pop_front (); } } if (!s) { Sleep (0); continue; } const double end = now () + (i++ % 2 ? 0.022 : 0.003); while (now () < end) Sleep (0); std::lock_guard l (m); pass (s.p); say (METransformNeedInput); } CoUninitialize (); }
	explicit Cardlike (IMFTransform* t) { t->AddRef (); in.p = t; MFCreateEventQueue (q.put ()); MFCreateAttributes (at.put (), 4); at->SetUINT32 (MF_TRANSFORM_ASYNC, TRUE); } ~Cardlike () { quit = true; if (worker.joinable ()) worker.join (); q->Shutdown (); }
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
		std::lock_guard l (m); if (!may) return MF_E_NOTACCEPTING; may--; (void)a; (void)f; if (uneven) { Com<IMFSample> k; s->AddRef (); k.p = s; todo.push_back (std::move (k)); return S_OK; } const HRESULT h = pass (s); if (SUCCEEDED (h)) say (METransformNeedInput); return h;
	}
	HRESULT pass (IMFSample* s)
	{
		const HRESULT h = in->ProcessInput (0, s, 0); if (FAILED (h)) return h;
		for (;;) { Com<IMFSample> o; Com<IMFMediaBuffer> b; MFCreateSample (o.put ()); MFCreateMemoryBuffer (std::max<DWORD> (size, 640 * 360 * 2), b.put ()); o->AddBuffer (b.p); MFT_OUTPUT_DATA_BUFFER d {}; d.pSample = o.p; DWORD st = 0; if (FAILED (in->ProcessOutput (0, 1, &d, &st))) break; if (!told && ready.empty ()) say (METransformHaveOutput); ready.push_back (o); say (METransformHaveOutput); } return S_OK;
	}
	HRESULT STDMETHODCALLTYPE ProcessOutput (DWORD, DWORD, MFT_OUTPUT_DATA_BUFFER* b, DWORD*) override { std::lock_guard l (m); if (!has) return E_UNEXPECTED; has--; if (!told) { told = true; b->dwStatus = MFT_OUTPUT_DATA_BUFFER_FORMAT_CHANGE; return MF_E_TRANSFORM_STREAM_CHANGE; } if (ready.empty ()) return E_UNEXPECTED; b->pSample = ready.front ().p; b->pSample->AddRef (); ready.pop_front (); return S_OK; }
};
static void cardlike (bool uneven)
{
	Stage s; if (!s.start (640, 360)) return; IMFActivate** a = nullptr; UINT32 n = 0; const MFT_REGISTER_TYPE_INFO o {MFMediaType_Video, MFVideoFormat_H264}; if (FAILED (MFTEnumEx (MFT_CATEGORY_VIDEO_ENCODER, MFT_ENUM_FLAG_SYNCMFT, nullptr, &o, &a, &n)) || !n) return; Com<IMFTransform> t; a[0]->ActivateObject (__uuidof (IMFTransform), t.out ()); if (!t) return; Com<IMFTransform> c; auto* const like = new Cardlike (t.p); c.p = like; if (uneven) { like->uneven = true; like->worker = std::thread ([like] { like->work (); }); } auto e = Pack::with (s.dev.p, {640, 360, 30, 4000000}, c.p); IS (e != nullptr); if (!e) return; std::vector<Packet> v;
	if (uneven) // sometimes quick, sometimes slower than a picture lasts, and quick enough on the whole
	{
		std::vector<Com<ID3D11Texture2D>> two; for (int i = 0; i < 2; i++) two.push_back (painted (s, i)); int lost = 0; double behind = 0; const double from = now (); for (int i = 0; i < 240; i++) { while (now () < from + i / 60.0) Sleep (0); lost += !e->give (two[(size_t)i % 2].p, i); behind = std::max (behind, e->behind ()); for (auto& x : e->take ()) v.push_back (x); } Sleep (400); for (auto& x : e->take ()) v.push_back (x); printf ("an uneven one: %d of 240 lost, %zu came out, at most %.0f ms behind. %s\n", lost, v.size (), behind * 1000, utf8 (e->why).c_str ()); IS (lost == 0 && v.size () >= 236 && !e->broken ()); return;
	}
	for (int i = 0; i < 60; i++) { const auto p = painted (s, i); for (int k = 0; !e->give (p.p, i) && k < 200; k++) Sleep (5); for (auto& x : e->take ()) v.push_back (x); } Sleep (300); for (auto& x : e->take ()) v.push_back (x); printf ("one like a card's: %zu of 60 came out, the first at %lld%s. %s\n", v.size (), v.empty () ? -1LL : (long long)v[0].at, !v.empty () && v[0].key ? ", complete" : "", utf8 (e->why).c_str ()); IS (v.size () >= 55 && !e->broken () && v[0].key && v[0].at == 0);
}
// NVIDIA's encoder, or something that behaves like it, as there's no such card here: pictures go in and come out in turn, the
// rest wait behind them, and asking for one waits for it. It also minds its manners being followed.
namespace nvlike
{
	struct Bits { bool busy = false, done = false; std::vector<uint8_t> d; uint64_t at = 0; }; struct Pic { bool in = false; };
	static std::mutex m; static std::condition_variable cv; static std::deque<Bits*> todo; static std::thread worker; static bool quit; static int open = 0, pics = 0, bitses = 0, held = 0, rude = 0, most = 0, failAt = -1, given = 0, refuse = 0; static double slow = 1; static NV_ENC_CONFIG got; static NV_ENC_INITIALIZE_PARAMS gotInit;
	static void work () { for (int i = 0;; i++) { Bits* b; { std::unique_lock l (m); cv.wait (l, [] { return quit || !todo.empty (); }); if (todo.empty ()) return; b = todo.front (); } const double end = now () + (i % 20 == 7 ? 0.09 : 0.009) * slow; while (now () < end) Sleep (0); { std::lock_guard l (m); todo.pop_front (); b->done = true; } cv.notify_all (); } }
	static NVENCSTATUS NVENCAPI openIt (NV_ENC_OPEN_ENCODE_SESSION_EX_PARAMS* p, void** o) { if (refuse == 1) return NV_ENC_ERR_OUT_OF_MEMORY; if (!p->device || p->deviceType != NV_ENC_DEVICE_TYPE_DIRECTX || p->version != NV_ENC_OPEN_ENCODE_SESSION_EX_PARAMS_VER) rude++; open++; quit = false; given = 0; *o = &open; worker = std::thread (work); return NV_ENC_SUCCESS; }
	static NVENCSTATUS NVENCAPI preset (void*, GUID, GUID, NV_ENC_TUNING_INFO, NV_ENC_PRESET_CONFIG* c) { if (c->version != NV_ENC_PRESET_CONFIG_VER || c->presetCfg.version != NV_ENC_CONFIG_VER) rude++; c->presetCfg.frameIntervalP = 3; c->presetCfg.rcParams.enableAQ = 1; return NV_ENC_SUCCESS; }
	static NVENCSTATUS NVENCAPI init (void*, NV_ENC_INITIALIZE_PARAMS* p) { if (refuse == 2) return NV_ENC_ERR_INVALID_PARAM; gotInit = *p; got = *p->encodeConfig; return NV_ENC_SUCCESS; }
	static NVENCSTATUS NVENCAPI reg (void*, NV_ENC_REGISTER_RESOURCE* r) { if (!r->resourceToRegister || r->bufferFormat != NV_ENC_BUFFER_FORMAT_NV12) rude++; pics++; r->registeredResource = new Pic; return NV_ENC_SUCCESS; }
	static NVENCSTATUS NVENCAPI unreg (void*, void* r) { if (((Pic*)r)->in) rude++; delete (Pic*)r; pics--; return NV_ENC_SUCCESS; }
	static NVENCSTATUS NVENCAPI map (void*, NV_ENC_MAP_INPUT_RESOURCE* p) { std::lock_guard l (m); auto* q = (Pic*)p->registeredResource; if (q->in) rude++; q->in = true; held++; p->mappedResource = q; p->mappedBufferFmt = NV_ENC_BUFFER_FORMAT_NV12; return NV_ENC_SUCCESS; }
	static NVENCSTATUS NVENCAPI unmap (void*, void* p) { std::lock_guard l (m); if (!((Pic*)p)->in) rude++; ((Pic*)p)->in = false; held--; return NV_ENC_SUCCESS; }
	static NVENCSTATUS NVENCAPI makeBits (void*, NV_ENC_CREATE_BITSTREAM_BUFFER* b) { bitses++; b->bitstreamBuffer = new Bits; return NV_ENC_SUCCESS; }
	static NVENCSTATUS NVENCAPI dropBits (void*, void* b) { if (((Bits*)b)->busy && failAt < 0) rude++; { std::unique_lock l (m); cv.wait_for (l, std::chrono::seconds (3), [&] { return std::find (todo.begin (), todo.end (), (Bits*)b) == todo.end (); }); } delete (Bits*)b; bitses--; return NV_ENC_SUCCESS; }
	static NVENCSTATUS NVENCAPI encode (void*, NV_ENC_PIC_PARAMS* p)
	{
		std::lock_guard l (m); if (p->encodePicFlags & NV_ENC_PIC_FLAG_EOS) return NV_ENC_SUCCESS; if (given == failAt) return NV_ENC_ERR_GENERIC; auto* b = (Bits*)p->outputBitstream; if (b->busy || !((Pic*)p->inputBuffer)->in || p->version != NV_ENC_PIC_PARAMS_VER) rude++; const bool key = !(given++ % (int)got.gopLength) || (p->encodePicFlags & NV_ENC_PIC_FLAG_FORCEIDR); b->busy = true; b->done = false; b->at = p->inputTimeStamp; b->d.clear ();
		const auto put = [&] (std::initializer_list<int> v) { for (int k : {0, 0, 0, 1}) b->d.push_back ((uint8_t)k); for (int k : v) b->d.push_back ((uint8_t)k); }; if (key) { put ({0x67, 0x64, 0, 0x1f, 0xac, 0xd9, 0x40}); put ({0x68, 0xeb, 0xe3, 0xcb}); } put ({key ? 0x65 : 0x41, 0x88, 0x84, (given & 127) | 128}); todo.push_back (b); most = std::max (most, (int)todo.size ()); cv.notify_all (); return NV_ENC_SUCCESS;
	}
	static NVENCSTATUS NVENCAPI lock (void*, NV_ENC_LOCK_BITSTREAM* p) { std::unique_lock l (m); auto* b = (Bits*)p->outputBitstream; if (!b->busy) { rude++; return NV_ENC_ERR_INVALID_CALL; } cv.wait (l, [&] { return b->done; }); p->bitstreamBufferPtr = b->d.data (); p->bitstreamSizeInBytes = (uint32_t)b->d.size (); p->outputTimeStamp = b->at; return NV_ENC_SUCCESS; }
	static NVENCSTATUS NVENCAPI unlock (void*, void* b) { std::lock_guard l (m); ((Bits*)b)->busy = false; return NV_ENC_SUCCESS; }
	static NVENCSTATUS NVENCAPI end (void*) { { std::lock_guard l (m); quit = true; } cv.notify_all (); if (worker.joinable ()) worker.join (); open--; return NV_ENC_SUCCESS; }
	static NVENCSTATUS NVENCAPI make (NV_ENCODE_API_FUNCTION_LIST* f) { f->nvEncOpenEncodeSessionEx = openIt; f->nvEncGetEncodePresetConfigEx = preset; f->nvEncInitializeEncoder = init; f->nvEncRegisterResource = reg; f->nvEncUnregisterResource = unreg; f->nvEncMapInputResource = map; f->nvEncUnmapInputResource = unmap; f->nvEncCreateBitstreamBuffer = makeBits; f->nvEncDestroyBitstreamBuffer = dropBits; f->nvEncEncodePicture = encode; f->nvEncLockBitstream = lock; f->nvEncUnlockBitstream = unlock; f->nvEncDestroyEncoder = end; return NV_ENC_SUCCESS; }
	static bool tidy () { const bool ok = !open && !pics && !bitses && !held && !rude; if (!ok) printf ("left behind: %d open, %d pictures, %d for what comes out, %d held, rude %d times\n", open, pics, bitses, held, rude); return ok; }
}
static void ways () // each way through the card: are the colours right, and does it go on?
{
	Stage s; if (!s.start (640, 360)) return; const auto p = painted (s, 3); Image want (640, 360); { D3D11_TEXTURE2D_DESC d; p->GetDesc (&d); d.Usage = D3D11_USAGE_STAGING; d.BindFlags = 0; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ; d.MiscFlags = 0; Com<ID3D11Texture2D> r; s.dev->CreateTexture2D (&d, nullptr, r.put ()); s.ctx->CopyResource (r.p, p.p); D3D11_MAPPED_SUBRESOURCE m {}; s.ctx->Map (r.p, 0, D3D11_MAP_READ, 0, &m); for (int y = 0; y < 360; y++) memcpy (&want.px[(size_t)y * 640], (const char*)m.pData + (size_t)y * m.RowPitch, 2560); s.ctx->Unmap (r.p, 0); }
	std::vector<uint8_t> right (640 * 360 * 3 / 2); toNv12 (want.px.data (), 640, 640, 360, right.data ()); int could = 0;
	for (const char* way : Change::WAYS)
	{
		std::wstring why; const auto c = Change::make (way, s.dev.p, 640, 360, 4, why); if (!c) { printf ("by %s: not here (%s)\n", way, utf8 (why).c_str ()); continue; } bool ok = true; for (int round = 0; round < 3; round++) for (int k = 0; k < 4; k++) ok = c->go (p.p, k) && c->wait (k) && ok; Com<ID3D11DeviceContext> x; c->dev->GetImmediateContext (x.put ()); D3D11_TEXTURE2D_DESC d; c->to[2]->GetDesc (&d); d.Usage = D3D11_USAGE_STAGING; d.BindFlags = 0; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ; d.MiscFlags = 0; Com<ID3D11Texture2D> r; D3D11_MAPPED_SUBRESOURCE m {}; int worst = 0; int64_t off = 0;
		if (FAILED (c->dev->CreateTexture2D (&d, nullptr, r.put ()))) { printf ("by %s: it can't be read back\n", way); continue; } x->CopyResource (r.p, c->to[2].p); if (FAILED (x->Map (r.p, 0, D3D11_MAP_READ, 0, &m))) { printf ("by %s: it can't be read back\n", way); continue; }
		for (int y = 0; y < 540; y++) for (int q = 0; q < 640; q++) { const int a = std::abs ((int)((const uint8_t*)m.pData)[(size_t)y * m.RowPitch + (size_t)q] - right[(size_t)y * 640 + (size_t)q]); worst = std::max (worst, a); off += a > 3; }
		x->Unmap (r.p, 0); printf ("by %s: worst %d, %lld points of 345600 off\n", way, worst, (long long)off); IS (ok && off < 2500); could++;
	}
	IS (could >= 1);
}
static void direct ()
{
	using namespace nvlike; Stage s; if (!s.start (640, 360)) return; Nv::start = (void*)&nvlike::make; std::wstring no; const Pack::Want w {640, 360, 60, 4000000};
	{
		auto e = Pack::direct (s.dev.p, w, no); if (!e) { printf ("NVIDIA's way can't be tried here: %s\n", utf8 (no).c_str ()); IS (false); Nv::start = nullptr; return; }
		IS (got.frameIntervalP == 1 && !got.rcParams.enableAQ && got.gopLength == 60 && got.rcParams.averageBitRate == 4000000 && gotInit.encodeWidth == 640 && gotInit.frameRateNum == 60);
		std::vector<Com<ID3D11Texture2D>> two; for (int i = 0; i < 2; i++) two.push_back (painted (s, i)); std::vector<Packet> v; int lost = 0; double behind = 0, longest = 0; const double from = now ();
		for (int i = 0; i < 300; i++) { while (now () < from + i / 60.0) Sleep (0); if (i == 90) e->key (); const double t = now (); lost += !e->give (two[(size_t)i % 2].p, i); longest = std::max (longest, now () - t); behind = std::max (behind, e->behind ()); for (auto& x : e->take ()) v.push_back (x); } Sleep (500); for (auto& x : e->take ()) v.push_back (x);
		bool order = true; for (size_t i = 0; i < v.size (); i++) order = order && v[i].at == (int64_t)i * 1500; printf ("NVIDIA's way: %d of 300 lost, %zu came out, up to %d at once, at most %.0f ms behind, handing one over took at most %.1f ms\n", lost, v.size (), most, behind * 1000, longest * 1000);
		IS (lost == 0 && v.size () == 300 && order && most > 3); IS (!v.empty () && v[0].key && v.size () > 90 && v[90].key && !v[91].key && e->sps.size () > 4 && e->pps.size () > 2 && !e->broken ());
		for (int i = 300; i < 306; i++) e->give (two[0].p, i); // (and stopping with some still under way)
	}
	IS (tidy ()); slow = 8; { auto e = Pack::direct (s.dev.p, w, no); IS (e != nullptr); if (e) { int lost = 0; const auto p = painted (s, 1); const double t = now (); for (int i = 0; i < 40; i++) lost += !e->give (p.p, i); printf ("far too slow: %d of 40 left out, in %.0f ms\n", lost, (now () - t) * 1000); IS (lost >= 26 && !e->broken () && now () - t < 1); } } IS (tidy ()); slow = 1;
	failAt = 35; { auto e = Pack::direct (s.dev.p, w, no); IS (e != nullptr); if (e) { const auto p = painted (s, 1); for (int i = 0; i < 60; i++) { e->give (p.p, i); Sleep (16); e->take (); } const bool is = e->broken (); printf ("stopped by the driver: %d, worked before: %d. %s\n", is, e->worked (), utf8 (e->why).c_str ()); IS (e->broken () && !e->why.empty () && e->worked () && !e->give (p.p, 99)); } } failAt = -1; IS (tidy ());
	for (refuse = 1; refuse < 3; refuse++) { no.clear (); IS (!Pack::direct (s.dev.p, w, no) && !no.empty ()); IS (tidy ()); } refuse = 0; Nv::start = nullptr;
}
// Five sounds, each a note of its own: does each come back in its own place?
static int noteOf (const std::vector<int16_t>& q) { int n = 0; for (size_t i = 1; i < q.size () / 2; i++) n += (q[i * 2] >= 0) != (q[i * 2 - 2] >= 0); return q.empty () ? 0 : (int)std::lround (n * 24000.0 / ((double)q.size () / 2)); }
static void five (const Shape& like, const std::vector<Packet>& pictures)
{
	Shape z = like; z.sounds = {"Everything", "Desktop", "Voice chat", "Mic", "Music"}; const fs::path f = dir / L"five.mp4"; Mp4 m; IS (m.open (_wfopen (f.c_str (), L"wb"), z)); for (auto p : pictures) { p.at -= 900000; m.add (p); }
	for (int k = 0; k < 5; k++) { const auto o = Voice::make (); int64_t at = 0; for (int b = 0; b < 141; b++) { int16_t d[2048]; for (int i = 0; i < 1024; i++) d[i * 2] = d[i * 2 + 1] = (int16_t)(9000 * std::sin ((b * 1024 + i) * 6.283185307 * 300 * (k + 1) / 48000)); for (auto& x : o->give (d, 1024)) { m.add ({std::make_shared<Bytes> (std::move (x)), k + 1, at, true}); at += 1024; } } } IS (m.finish ());
	for (int k = 0; k < 5; k++) { const int n = noteOf (soundOf (f, k, 0.5, 2.5)); printf ("track %d: %d, should be %d\n", k, n, 300 * (k + 1)); IS (std::abs (n - 300 * (k + 1)) < 12); }
	std::atomic<float> part {0}; std::atomic<bool> stop {false}; std::wstring why; const auto heard = [&] (std::vector<float> loud, const wchar_t* n) { Make k; k.parts = {{f, 0.4, 2.6}}; k.to = dir / n; k.loud = std::move (loud); return make (k, part, stop, why) ? noteOf (soundOf (k.to, 0, 0.3, 1.8)) : -1; };
	const int all = heard ({1, 1, 1, 1}, L"five-all.mp4"), mic = heard ({0, 0, 1, 0}, L"five-mic.mp4"), chat = heard ({0, 1, 0, 0}, L"five-chat.mp4"); printf ("trimmed: %d for everything, %d for the mic, %d for the chat\n", all, mic, chat); IS (std::abs (all - 300) < 12 && std::abs (mic - 1200) < 12 && std::abs (chat - 900) < 12);
	IS (splitSound (f, dir / L"five", stop)); for (int k = 1; k < 5; k++) { const auto d = readFile (dir / L"five" / (std::to_wstring (k) + L".wav")); std::vector<int16_t> q (96000 * 2); if (d.size () > 44 + 48000 + q.size () * 2) memcpy (q.data (), d.data () + 44 + 48000, q.size () * 2); IS (std::abs (noteOf (q) - 300 * (k + 1)) < 12); } // (what the sliders play)
}
static bool packing ()
{
	Stage s; if (!s.start (640, 360)) { printf ("no graphics at all\n"); IS (false); return false; } printf ("graphics: %s\n", s.warp ? "by the processor" : "a card"); auto e = Pack::make (s.dev.p, {640, 360, 30, 4000000}); if (!e) { printf ("this Windows can't make videos: the rest is left out\n"); return false; } printf ("packed by: %s%s\n", utf8 (e->name).c_str (), e->card ? " (card)" : "");
	std::vector<Packet> v, a[2]; for (int i = 0; i < 90; i++) { const auto t = painted (s, i); for (int k = 0; !e->give (t.p, 300 + i) && k < 100; k++) { for (auto& p : e->take ()) v.push_back (p); Sleep (5); } for (auto& p : e->take ()) v.push_back (p); } for (int i = 0; i < 50 && v.size () < 85; i++) { Sleep (10); for (auto& p : e->take ()) v.push_back (p); }
	IS (v.size () >= 80); IS (!v.empty () && v[0].key && v[0].at == 900000); int keys = 0; for (const auto& p : v) keys += p.key; IS (keys >= 3 && keys < 20); IS (e->sps.size () > 4 && e->pps.size () > 2); IS (!e->broken ()); if (v.empty ()) return false;
	for (int k = 0; k < 2; k++) { auto o = Voice::make (); IS (o != nullptr); if (!o) return false; int64_t at = 0; for (int b = 0; b < 141; b++) { int16_t d[2048]; for (int i = 0; i < 1024; i++) { const int n = b * 1024 + i; const bool on = n >= 48000 * (1 + k) && n < 48000 * (1 + k) + 9600; d[i * 2] = d[i * 2 + 1] = (int16_t)(on ? 16000 * std::sin (n * 0.13) : 0); } for (auto& x : o->give (d, 1024)) { a[k].push_back ({std::make_shared<Bytes> (std::move (x)), k + 1, at, true}); at += 1024; } } }
	Shape z; z.w = 640; z.h = 360; z.fps = 30; z.sps = e->sps; z.pps = e->pps; z.sounds = {"Everything", "Game", "Mic"}; const fs::path f = dir / L"made.mp4"; Mp4 m; IS (m.open (_wfopen (f.c_str (), L"wb"), z)); for (auto p : v) { p.at -= 900000; IS (m.add (p)); } for (int k = 0; k < 2; k++) for (const auto& p : a[k]) if (p.at >= 0) { m.add (p); if (!k) { auto q = p; q.track = 3; m.add (q); } } IS (m.finish ());
	five (z, v); const auto c = clipInfo (f); printf ("made: %d x %d, %d fps, %d sounds, %.2f s\n", c.w, c.h, c.fps, c.sounds, c.length); IS (c.w == 640 && c.h == 360 && c.fps == 30 && c.sounds == 3 && std::abs (c.length - 3) < 0.25);
	const Image i = frameAt (f, 1); const int x = whiteAt (i, 130); printf ("the square at 1 s: %d\n", x); IS (i.w == 640 && std::abs (x - 120) <= 4); IS (i && near_ (i.at (500, 300), 0x606060, 5)); IS (i && near_ (i.at (70, 230), 0xE02010, 12));
	for (int k = 0; k < 2; k++) { const auto q = soundOf (f, k, 0, 2.9); int at = -1; for (size_t n = 0; n < q.size () / 2; n++) if (std::abs ((int)q[n * 2]) > 5000) { at = (int)n; break; } printf ("sound %d starts %.1f ms from where it should\n", k, (at - 48000 * (1 + k)) / 48.0); IS (std::abs (at - 48000 * (1 + k)) < 400); }
	const auto loudest = [] (const std::vector<int16_t>& q) { int t = 0; for (const auto n : q) t = std::max (t, std::abs ((int)n)); return t; };
	{ std::atomic<float> part {0}; std::atomic<bool> stop {false}; std::wstring why; Make k; k.parts = {{f, 0.5, 2.5}}; k.to = dir / L"tall.mp4"; k.cut = Cut::tall; k.centre = 0.2; k.loud = {1, 0}; IS (make (k, part, stop, why)); const auto q = clipInfo (k.to); printf ("tall: %d x %d, %.2f s, %d sounds. %s\n", q.w, q.h, q.length, q.sounds, utf8 (why).c_str ()); IS (q.h == 360 && q.w == 202 && std::abs (q.length - 2) < 0.12 && q.sounds == 1); IS (part > 0.99f); const Image j = frameAt (k.to, 0.5); const int at = whiteAt (j, 130), want = 120 - cutOf (640, 360, Cut::tall, 0.2).x; printf ("in the tall one: %d, should be %d\n", at, want); IS (std::abs (at - want) <= 4); IS (loudest (soundOf (k.to, 0, 0.4, 0.8)) < 300); IS (loudest (soundOf (k.to, 0, 1.45, 1.75)) > 10000);
	  Make two; two.parts = {{f, 0, 1}, {f, 2, 3}}; two.to = dir / L"two.mp4"; two.most = 0.2; IS (make (two, part, stop, why)); const auto r = clipInfo (two.to); std::error_code no; printf ("joined: %d x %d, %.2f s, %d bytes\n", r.w, r.h, r.length, (int)fs::file_size (two.to, no)); IS (std::abs (r.length - 2) < 0.15 && fs::file_size (two.to, no) <= 200000); const Image g = frameAt (two.to, 1.5); if (g) printf ("in the second part: %d of %d\n", whiteAt (g, 130 * g.h / 360) * 640 / g.w, 300); IS (g && std::abs (whiteAt (g, 130 * g.h / 360) * 640 / g.w - 300) <= 8);
	  Make same; same.parts = {{f}}; same.to = dir / L"same.mp4"; IS (make (same, part, stop, why)); IS (readFile (same.to) == readFile (f)); IS (splitSound (f, dir / L"split", stop)); IS (fs::file_size (dir / L"split" / L"2.wav", no) > 500000 && !fs::exists (dir / L"split" / L"0.wav", no)); }
	return true;
}
struct Pretend final : public Grab { bool first = true; bool look () override { return std::exchange (first, false); } }; static ID3D11Device* pretendOn; static HCURSOR pretendWith;
static void pointer () // each kind of pointer, on top of a plain blue screen
{
	Stage s; if (!s.start (640, 360)) return; pretendOn = s.dev.p; for (const auto id : {IDC_ARROW, IDC_IBEAM, IDC_HAND})
	{
		pretendWith = LoadCursorW (nullptr, id); Grab::instead = [] (ID3D11Device*) -> std::unique_ptr<Grab> { auto p = std::make_unique<Pretend> (); std::vector<uint32_t> px (640 * 360, 0xFF2040E0); D3D11_TEXTURE2D_DESC d {}; d.Width = p->w = 640; d.Height = p->h = 360; d.MipLevels = d.ArraySize = 1; d.Format = DXGI_FORMAT_B8G8R8A8_UNORM; d.SampleDesc.Count = 1; d.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET; const D3D11_SUBRESOURCE_DATA q {px.data (), 2560, 0}; pretendOn->CreateTexture2D (&d, &q, p->tex.put ()); int x = 0, y = 0; p->shape = arrowOf (pretendWith, x, y); p->shapes = 1; p->pointed = (bool)p->shape; p->px = 300; p->py = 200; return p; };
		Stage z; z.start (640, 360); pretendOn = z.dev.p; z.set ({"p", {{"a", "screen", "", ""}}}, false); for (int i = 0; i < 60; i++) { z.draw ({}, true); Sleep (10); } const Image i = z.copy (640); int changed = 0, outside = 0; if (i) for (int y = 0; y < 360; y++) for (int x = 0; x < 640; x++) if (!near_ (i.at (x, y), 0x2040E0, 3)) { changed++; if (x < 300 || y < 200 || x >= 364 || y >= 264) outside++; } printf ("a pointer: %d points of it seen, %d where they shouldn't be\n", changed, outside); IS (changed > 15 && changed < 1500 && !outside); if (id == IDC_ARROW) writeFile (dir / L"pointer.png", encode (i, Kind::png));
	}
	Grab::instead = nullptr;
}
static std::vector<double> timesIn (const fs::path& p) // when each picture of a file is shown
{
	std::vector<double> v; Com<IMFSourceReader> r; if (FAILED (MFCreateSourceReaderFromURL (p.c_str (), nullptr, r.put ()))) return v; r->SetStreamSelection ((DWORD)MF_SOURCE_READER_ALL_STREAMS, FALSE); r->SetStreamSelection ((DWORD)MF_SOURCE_READER_FIRST_VIDEO_STREAM, TRUE); for (;;) { DWORD f = 0; LONGLONG t = 0; Com<IMFSample> s; if (FAILED (r->ReadSample ((DWORD)MF_SOURCE_READER_FIRST_VIDEO_STREAM, 0, nullptr, &f, &t, s.put ())) || f & MF_SOURCE_READERF_ENDOFSTREAM) return v; if (s) v.push_back ((double)t / 1e7); }
}
struct Uneven final : public Grab // a game that shows about 55 pictures a second, never quite in step
{
	static inline std::vector<double> shown; static inline std::mutex m; double next = 0; int n = 0; Com<ID3D11DeviceContext> x;
	bool look () override { const double t = now (); if (!next) next = t; if (t < next) return false; if (!n) { at = next = t; } else at = next; n++; came++; { std::lock_guard l (m); shown.push_back (at); } next += (n % 7 == 3 ? 27 : n % 5 == 1 ? 12 : 18) / 1000.0; const float c[4] {(float)(n % 50) / 50, 0.3f, 0.2f, 1}; Com<ID3D11Device> d; tex->GetDevice (d.put ()); Com<ID3D11RenderTargetView> v; if (SUCCEEDED (d->CreateRenderTargetView (tex.p, nullptr, v.put ()))) x->ClearRenderTargetView (v.p, c); return true; }
};
static void following () // what's shown is what's recorded, at the time it was
{
	Uneven::shown.clear (); std::vector<Kept> got; std::mutex lock;
	{
		Engine::Out o; o.kept = [&] (Kept k) { std::lock_guard l (lock); got.push_back (std::move (k)); }; Engine e (std::move (o)); Config c; c.h = 360; c.fps = 60; c.onlyGames = false; c.hold = true; Grab::instead = [] (ID3D11Device* on) -> std::unique_ptr<Grab> { auto p = std::make_unique<Uneven> (); D3D11_TEXTURE2D_DESC d {}; d.Width = (UINT)(p->w = 640); d.Height = (UINT)(p->h = 360); d.MipLevels = d.ArraySize = 1; d.Format = DXGI_FORMAT_B8G8R8A8_UNORM; d.SampleDesc.Count = 1; d.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET; if (FAILED (on->CreateTexture2D (&d, nullptr, p->tex.put ()))) return nullptr; on->GetImmediateContext (p->x.put ()); return p; };
		e.set (c); e.scene ({"x", {{"a", "screen", "", ""}}}); Sleep (5000); const auto st = e.status (); IS (e.save (3, dir / L"uneven.mp4")); for (int i = 0; i < 80; i++) { Sleep (100); std::lock_guard l (lock); if (!got.empty ()) break; } printf ("following: %d fps, %lld of %lld missed, %.1f s held\n", st.fps, (long long)st.missed, (long long)st.all, st.held); IS (st.missed * 20 < st.all);
	}
	Grab::instead = nullptr; IS (got.size () == 1 && got[0].ok); if (got.empty () || !got[0].ok) return;
	const auto when = timesIn (got[0].file); int right = 0; double worst = 0; std::vector<double> gaps, real; for (size_t i = 1; i < when.size (); i++) gaps.push_back (when[i] - when[i - 1]); for (size_t i = 1; i < Uneven::shown.size (); i++) real.push_back (Uneven::shown[i] - Uneven::shown[i - 1]);
	size_t best = 0; int most = -1; for (size_t o = 0; o + gaps.size () <= real.size (); o++) { int k = 0; for (size_t i = 0; i < gaps.size (); i++) k += std::abs (gaps[i] - real[o + i]) < 0.0006; if (k > most) { most = k; best = o; } } right = most; (void)worst; (void)best; printf ("%zu pictures in the clip, %d of %zu gaps just as they were shown\n", when.size (), right, gaps.size ()); IS (gaps.size () > 100 && right * 10 > (int)gaps.size () * 8);
}
static void offTheScreen () // read off it, with the pointer on top
{
	Stage s; if (!s.start (640, 360)) return; const auto all = screens (); if (all.empty ()) return; const auto g = outGrab (s.dev.p, all[0].h, nullptr, true); printf ("reading it off the screen: %s\n", g ? "yes" : "no"); if (!g) return; WNDCLASSW c {}; c.lpfnWndProc = DefWindowProcW; c.hCursor = LoadCursorW (nullptr, IDC_ARROW); c.lpszClassName = L"NabbedShows"; RegisterClassW (&c); const HWND w = CreateWindowExW (WS_EX_TOPMOST | WS_EX_NOACTIVATE, L"NabbedShows", L"", WS_POPUP | WS_VISIBLE, 0, 0, 300, 300, nullptr, nullptr, nullptr, nullptr); SetCursorPos (150, 150);
	const auto paint = [&] (int v) { const HDC d = GetDC (w); const HBRUSH b = CreateSolidBrush (RGB (v, 40, 0)); const RECT q {0, 0, 300, 300}; FillRect (d, &q, b); DeleteObject (b); ReleaseDC (w, d); GdiFlush (); MSG m; while (PeekMessageW (&m, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW (&m); }; int fresh = 0; const double from = now (); for (int i = 0; now () < from + 2; i++) { paint (i % 200); fresh += g->look (); Sleep (8); }
	for (int i = 0; i < 20; i++) { paint (201); g->look (); Sleep (20); } printf ("%d new ones of %d there were, %d x %d, pointer %d at %d, %d (%d x %d)\n", fresh, (int)g->came, g->w, g->h, g->pointed, g->px, g->py, g->shape.w, g->shape.h); IS (g->w == all[0].box.w && g->h == all[0].box.h && fresh > 20 && g->came >= 20 && !g->over);
	if (g->tex) { D3D11_TEXTURE2D_DESC d; g->tex->GetDesc (&d); d.Usage = D3D11_USAGE_STAGING; d.BindFlags = 0; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ; Com<ID3D11Texture2D> r; s.dev->CreateTexture2D (&d, nullptr, r.put ()); s.ctx->CopyResource (r.p, g->tex.p); D3D11_MAPPED_SUBRESOURCE m {}; if (SUCCEEDED (s.ctx->Map (r.p, 0, D3D11_MAP_READ, 0, &m))) { const uint32_t p = *(const uint32_t*)((const char*)m.pData + (size_t)250 * m.RowPitch + 40 * 4); printf ("what's in it: %06X\n", p & 0xFFFFFF); IS (near_ (p, 0xC92800, 3)); s.ctx->Unmap (r.p, 0); } } DestroyWindow (w);
}
static void engine ()
{
	{ Stage s; IS (s.start (640, 360)); const auto all = screens (); IS (!all.empty ()); if (!all.empty ()) { const auto g = winGrab (s.dev.p, nullptr, all[0].h, true); printf ("Windows' own way of seeing a screen: %s\n", g ? "yes" : "no"); if (g) { bool saw = false; for (int i = 0; i < 100 && !saw; i++) { saw = g->look (); Sleep (10); } IS (saw && g->w == all[0].box.w && g->h == all[0].box.h);
		// something that never stops moving, looked at far less often than it changes: everything's still taken in, and what's found is the newest
		WNDCLASSW c {}; c.lpfnWndProc = DefWindowProcW; c.lpszClassName = L"NabbedMoves"; RegisterClassW (&c); const HWND w = CreateWindowExW (WS_EX_TOPMOST | WS_EX_NOACTIVATE, L"NabbedMoves", L"", WS_POPUP | WS_VISIBLE, 0, 0, 200, 200, nullptr, nullptr, nullptr, nullptr); const int64_t was = g->came; int looks = 0, shade = 0; const double from = now ();
		for (int i = 0; now () < from + 2; i++) { shade = i % 200; const HDC d = GetDC (w); const HBRUSH b = CreateSolidBrush (RGB (shade, 0, 0)); const RECT r {0, 0, 200, 200}; FillRect (d, &r, b); DeleteObject (b); ReleaseDC (w, d); GdiFlush (); MSG m; while (PeekMessageW (&m, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW (&m); if (i % 20 == 19) looks += g->look (); Sleep (5); }
		const int64_t came = g->came - was; printf ("%d looks at something moving, %d pictures came\n", looks, (int)came); IS (looks >= 5 && came > looks * 2); DestroyWindow (w); } } }
	std::mutex lock; std::vector<Kept> got; Engine e ({[&] (Kept k) { std::lock_guard l (lock); got.push_back (std::move (k)); }, nullptr, nullptr, nullptr}); Config c; c.h = 720; c.fps = 30; c.onlyGames = false; c.seconds = 3; e.set (c); e.scene ({"x", {{"a", "words", "HELLO", "", 0.2, 0.3, 0.6, 0.4}, {"b", "screen", "", ""}}}); const auto wait = [&] (size_t n) { for (int i = 0; i < 800; i++) { { std::lock_guard l (lock); if (got.size () >= n) return true; } Sleep (10); } return false; };
	Sleep (6000); auto s = e.status (); printf ("holding %.1f s, %d fps, %lld missed, %.1f MB, %s, %d x %d\n", s.held, s.fps, (long long)s.missed, s.memory / 1e6, utf8 (s.encoder).c_str (), s.w, s.h); IS (s.on && s.held > 2.5 && s.h == 720); for (int i = 0; i < 4; i++) if (e.sound ().level (i) > 0) printf ("something's heard on %s\n", CHANNEL[i]);
	const Image i = e.shot (); IS (i.w == s.w && i.h == 720); writeFile (dir / L"shot.png", encode (i, Kind::png)); IS (e.places ().size () == 2); e.mark (); Sleep (300); IS (e.save (2, dir / L"clip.mp4")); IS (wait (1)); if (got.empty ()) return;
	const auto k = got[0]; const auto q = clipInfo (k.file); printf ("saved %.2f s (%.2f read back), %d sounds, %zu marks. %s\n", k.length, q.length, q.sounds, k.marks.size (), utf8 (k.problem).c_str ()); IS (k.ok && !k.whole && k.length >= 1.9 && k.length < 3.4 && std::abs (q.length - k.length) < 0.2 && q.sounds == 5 && k.marks.size () == 1 && k.look.w == 640); IS (frameAt (k.file, 0.5).h == 720);
	{ // the encoder stops and another takes over: what was held is still there, and a clip across it is whole
		Engine::again = true; Sleep (1200); const double h = e.status ().held; const size_t had = got.size (); IS (h > 2.5); IS (e.save (3, dir / L"across.mp4")); IS (wait (had + 1)); { std::lock_guard l (lock); const Kept k = got.back (); const auto q = clipInfo (k.file); const Image a = frameAt (k.file, 0.4), z = frameAt (k.file, q.length - 0.2); printf ("across another encoder: %.1f s held, %.2f s saved, %d sounds. %s\n", h, q.length, q.sounds, utf8 (k.problem).c_str ()); IS (k.ok && q.length > 2.8 && q.length < 4.4 && q.sounds == 5 && a.h == 720 && z.h == 720); got.pop_back (); }
	}
	IS (e.record (dir / L"roll.mp4")); Sleep (1500); e.mark (); IS (e.recording () && e.status ().recorded > 0.5); c.fps = 60; e.set (c); Sleep (1500); e.stop (); IS (wait (2)); if (got.size () < 2) return; const auto r = got[1]; printf ("recorded %.2f s, %zu marks, look %d. %s\n", r.length, r.marks.size (), r.look.w, utf8 (r.problem).c_str ()); IS (r.ok && r.whole && r.length > 2.2 && r.length < 3.6 && r.marks.size () == 1 && r.marks[0] > 0.8 && r.marks[0] < 2 && r.look.w == 640); IS (clipInfo (r.file).fps <= 30);
	{ // a pause: a red scene, a pause with another behind it, and a blue one after
		const auto flat = [&] (uint32_t c, const wchar_t* n) { writeFile (dir / n, encode (Image (320, 180, c), Kind::png)); return Scene {"p", {{"p" + utf8 (n), "picture", utf8 ((dir / n).wstring ()), ""}}}; }; e.scene (flat (0xFFE02020, L"red.png")); Sleep (800); IS (e.record (dir / L"pause.mp4")); Sleep (1600); e.mark (); e.pause (true); Sleep (150); IS (e.status ().paused); e.scene (flat (0xFF20C020, L"green.png")); Sleep (1500); e.scene (flat (0xFF2040E0, L"blue.png")); Sleep (500); e.pause (false); Sleep (1800); e.mark (); IS (!e.status ().paused); e.stop (); IS (wait (3)); if (got.size () < 3) return; const auto p = got[2]; bool green = false; for (double t = 0.1; t < p.length - 0.1; t += 0.25) { const Image i = frameAt (p.file, t); if (i && (i.at (100, 300) >> 8 & 255) > 150) green = true; } const Image a = frameAt (p.file, 0.3), z = frameAt (p.file, p.length - 0.3); printf ("paused: %.2f s, marks at %.2f and %.2f, green %d\n", p.length, p.marks.size () > 0 ? p.marks[0] : -1, p.marks.size () > 1 ? p.marks[1] : -1, green); IS (p.ok && p.length > 2 && p.length < 4.2 && !green); IS (a && z && near_ (a.at (100, 300), 0xE02020, 14) && near_ (z.at (100, 300), 0x2040E0, 14)); IS (p.marks.size () == 2 && p.marks[1] - p.marks[0] < 2.2);
		Scene cut = flat (0xFF000000, L"cut.png"); { Image i (320, 180, 0xFFFF0000); for (int y = 0; y < 180; y++) for (int x = 160; x < 320; x++) i.at (x, y) = 0xFF0000FF; writeFile (dir / L"cut.png", encode (i, Kind::png)); } cut.has[0].left = 0.5; e.scene (cut); Sleep (700); const Image q = e.shot (); const auto at = e.places ().begin ()->second; printf ("cut: %.2f wide\n", at.w); IS (q && near_ (q.at (q.w / 2, 300), 0x0000FF, 6) && near_ (q.at (20, 300), 0, 4) && std::abs (at.w - 8.0 / 9 / ((double)q.w / q.h)) < 0.01);
		Scene other = flat (0xFFFFFFFF, L"white.png"); other.has[0].id = "w"; e.scene (other); Sleep (500); Scene none; e.scene (none, true); Sleep (120); const Image f = e.shot (); const int v = f ? (int)(f.at (100, 300) & 255) : -1; Sleep (500); const Image g = e.shot (); printf ("fading: %d, then %d\n", v, g ? (int)(g.at (100, 300) & 255) : -1); IS (v > 10 && v < 250 && g && (g.at (100, 300) & 255) < 4); e.scene ({"x", {{"b", "screen", "", ""}}});
	}
	Sleep (3000); s = e.status (); printf ("now %d fps, %.1f s held\n", s.fps, s.held); IS (s.on && s.held > 1); c.hold = false; e.set (c); Sleep (500); IS (!e.status ().on && !e.save (2, dir / L"no.mp4"));
}
int wmain ()
{
	setvbuf (stdout, nullptr, _IONBF, 0); CoInitializeEx (nullptr, COINIT_MULTITHREADED); wchar_t t[MAX_PATH]; GetTempPathW (MAX_PATH, t); dir = fs::path (t) / (L"nabbed-tests-" + std::to_wstring (GetTickCount64 ())); std::error_code no; fs::create_directories (dir, no);
	names (); holding (); making (); keeping (); if (packing ()) { ways (); direct (); cardlike (false); cardlike (true); pointer (); offTheScreen (); following (); engine (); } printf ("%d checks, %d not so\n", count, bad); if (const wchar_t* k = _wgetenv (L"NABBED_KEEP")) { fs::create_directories (k, no); for (const auto* f : {L"made.mp4", L"tall.mp4", L"clip.mp4", L"roll.mp4", L"shot.png"}) fs::copy_file (dir / f, fs::path (k) / f, fs::copy_options::overwrite_existing, no); } fs::remove_all (dir, no); return bad ? 1 : 0;
}
