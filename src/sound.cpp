#include "sound.h"
#include <audioclient.h>
#include <audiopolicy.h>
#include <mmdeviceapi.h>
#include <tlhelp32.h>
#include <initguid.h>
#include <functiondiscoverykeys_devpkey.h>
#include <cwctype>
#include <map>
#include <set>
#if __has_include(<audioclientactivationparams.h>)
#include <audioclientactivationparams.h>
#else
enum AUDIOCLIENT_ACTIVATION_TYPE { AUDIOCLIENT_ACTIVATION_TYPE_DEFAULT, AUDIOCLIENT_ACTIVATION_TYPE_PROCESS_LOOPBACK };
enum PROCESS_LOOPBACK_MODE { PROCESS_LOOPBACK_MODE_INCLUDE_TARGET_PROCESS_TREE, PROCESS_LOOPBACK_MODE_EXCLUDE_TARGET_PROCESS_TREE };
struct AUDIOCLIENT_PROCESS_LOOPBACK_PARAMS { DWORD TargetProcessId; PROCESS_LOOPBACK_MODE ProcessLoopbackMode; };
struct AUDIOCLIENT_ACTIVATION_PARAMS { AUDIOCLIENT_ACTIVATION_TYPE ActivationType; AUDIOCLIENT_PROCESS_LOOPBACK_PARAMS ProcessLoopbackParams; };
#define VIRTUAL_AUDIO_DEVICE_PROCESS_LOOPBACK L"VAD\\Process_Loopback"
#endif

namespace nabbed
{
Channel channelOf (std::wstring e)
{
	for (auto& c : e) c = (wchar_t)towlower (c); if (const auto p = e.find_last_of (L"\\/"); p != std::wstring::npos) e.erase (0, p + 1); if (e.size () > 4 && e.ends_with (L".exe")) e.resize (e.size () - 4);
	static const std::set<std::wstring> chat {L"discord", L"discordptb", L"discordcanary", L"vesktop", L"ts3client_win64", L"ts3client_win32", L"teamspeak", L"mumble", L"ms-teams", L"teams", L"zoom", L"skype", L"guilded", L"element", L"signal", L"telegram", L"whatsapp"}, music {L"nabbit", L"spotify", L"foobar2000", L"musicbee", L"winamp", L"aimp", L"itunes", L"applemusic", L"tidal", L"deezer", L"amazon music", L"youtube music", L"cider", L"strawberry"};
	return chat.count (e) ? CHAT : music.count (e) ? MUSIC : GAME;
}

void Pool::add (int64_t at, const int16_t* d, size_t n)
{
	std::lock_guard l (lock); for (size_t i = 0; i < n; i++) { const int64_t p = at + (int64_t)i; if (p < taken || p >= taken + SIZE) continue; const size_t k = (size_t)(p % SIZE) * 2; ring[k] += (float)d[i * 2] / 32768; ring[k + 1] += (float)d[i * 2 + 1] / 32768; }
}
void Pool::take (int64_t at, float* o, size_t n)
{
	std::lock_guard l (lock); if (at < taken || at > taken + SIZE) std::fill (ring.begin (), ring.end (), 0.f); // (after a gap, what's in here is old)
	for (size_t i = 0; i < n; i++) { const size_t k = (size_t)((at + (int64_t)i) % SIZE) * 2; o[i * 2] = ring[k]; o[i * 2 + 1] = ring[k + 1]; ring[k] = ring[k + 1] = 0; } taken = at + (int64_t)n;
}

// Windows answers a request for one program's sound on another thread
struct Answer final : IActivateAudioInterfaceCompletionHandler, IAgileObject
{
	std::atomic<ULONG> refs {1}; HANDLE done = CreateEventW (nullptr, TRUE, FALSE, nullptr); ~Answer () { CloseHandle (done); }
	HRESULT STDMETHODCALLTYPE QueryInterface (REFIID id, void** o) override { if (id == __uuidof (IUnknown) || id == __uuidof (IActivateAudioInterfaceCompletionHandler)) *o = (IActivateAudioInterfaceCompletionHandler*)this; else if (id == __uuidof (IAgileObject)) *o = (IAgileObject*)this; else { *o = nullptr; return E_NOINTERFACE; } AddRef (); return S_OK; }
	ULONG STDMETHODCALLTYPE AddRef () override { return ++refs; } ULONG STDMETHODCALLTYPE Release () override { const ULONG n = --refs; if (!n) delete this; return n; }
	HRESULT STDMETHODCALLTYPE ActivateCompleted (IActivateAudioInterfaceAsyncOperation*) override { SetEvent (done); return S_OK; }
};
struct Listener::Ear
{
	DWORD pid = 0; Channel to = GAME; bool mic = false, all = false; std::wstring id; Com<IAudioClient> client; Com<IAudioCaptureClient> in; int64_t at = -1; double tryAt = 0; HRESULT why = S_OK; std::vector<int16_t> hush;
	bool open ()
	{
		client = {}; in = {}; at = -1; const WAVEFORMATEX f {WAVE_FORMAT_PCM, 2, 48000, 192000, 4, 16, 0}; const DWORD any = 0x80000000 | 0x08000000; // (Windows changes it into this whatever it is)
		if (pid)
		{
			using F = HRESULT (STDAPICALLTYPE*) (LPCWSTR, REFIID, PROPVARIANT*, IActivateAudioInterfaceCompletionHandler*, IActivateAudioInterfaceAsyncOperation**); static const auto go = (F)(void*)GetProcAddress (LoadLibraryW (L"mmdevapi.dll"), "ActivateAudioInterfaceAsync"); if (!go) { why = E_NOTIMPL; return false; }
			AUDIOCLIENT_ACTIVATION_PARAMS a {}; a.ActivationType = AUDIOCLIENT_ACTIVATION_TYPE_PROCESS_LOOPBACK; a.ProcessLoopbackParams.TargetProcessId = pid; a.ProcessLoopbackParams.ProcessLoopbackMode = PROCESS_LOOPBACK_MODE_INCLUDE_TARGET_PROCESS_TREE; PROPVARIANT v {}; v.vt = VT_BLOB; v.blob.cbSize = sizeof a; v.blob.pBlobData = (BYTE*)&a;
			Com<IActivateAudioInterfaceAsyncOperation> op; Com<IUnknown> u; auto* h = new Answer; HRESULT got = E_FAIL; why = go (VIRTUAL_AUDIO_DEVICE_PROCESS_LOOPBACK, __uuidof (IAudioClient), &v, h, op.put ()); if (SUCCEEDED (why)) { why = WaitForSingleObject (h->done, 3000) == WAIT_OBJECT_0 ? op->GetActivateResult (&got, u.put ()) : E_FAIL; if (SUCCEEDED (why)) why = got; } h->Release ();
			if (FAILED (why) || !u || FAILED (why = u.as (client))) return false; why = client->Initialize (AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_LOOPBACK | any, 2000000, 0, &f, nullptr);
		}
		else
		{
			Com<IMMDeviceEnumerator> e; Com<IMMDevice> d; if (FAILED (why = CoCreateInstance (__uuidof (MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof (IMMDeviceEnumerator), e.out ()))) return false; if (id.empty () || FAILED (e->GetDevice (id.c_str (), d.put ()))) why = e->GetDefaultAudioEndpoint (mic ? eCapture : eRender, eConsole, d.put ());
			if (!d || FAILED (why = d->Activate (__uuidof (IAudioClient), CLSCTX_ALL, nullptr, client.out ()))) { client = {}; return false; } why = client->Initialize (AUDCLNT_SHAREMODE_SHARED, (mic ? 0 : AUDCLNT_STREAMFLAGS_LOOPBACK) | any, 2000000, 0, &f, nullptr);
		}
		if (FAILED (why) || FAILED (why = client->GetService (__uuidof (IAudioCaptureClient), in.out ())) || FAILED (why = client->Start ())) { client = {}; in = {}; return false; } return true;
	}
	bool hear (double now, Pool& p) // false: it's gone
	{
		UINT32 n = 0; HRESULT hr; while (SUCCEEDED (hr = in->GetNextPacketSize (&n)) && n)
		{
			BYTE* d = nullptr; DWORD fl = 0; UINT32 k = 0; if (FAILED (in->GetBuffer (&d, &k, &fl, nullptr, nullptr))) return false; const int64_t should = (int64_t)(now * 48000) - k; if (at < 0 || std::abs (at - should) > 4800) at = std::max<int64_t> (0, should); // (it started, or stopped for a while)
			if (!(fl & AUDCLNT_BUFFERFLAGS_SILENT)) p.add (at, (const int16_t*)d, k); at += k; in->ReleaseBuffer (k);
		}
		return SUCCEEDED (hr);
	}
	~Ear () { if (client) client->Stop (); }
};
std::vector<Listener::Mic> Listener::mics ()
{
	std::vector<Mic> v; Com<IMMDeviceEnumerator> e; Com<IMMDeviceCollection> c; UINT n = 0; if (FAILED (CoCreateInstance (__uuidof (MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof (IMMDeviceEnumerator), e.out ())) || FAILED (e->EnumAudioEndpoints (eCapture, DEVICE_STATE_ACTIVE, c.put ()))) return v; c->GetCount (&n);
	for (UINT i = 0; i < n; i++) { Com<IMMDevice> d; Com<IPropertyStore> p; LPWSTR id = nullptr; PROPVARIANT q; PropVariantInit (&q); if (FAILED (c->Item (i, d.put ())) || FAILED (d->GetId (&id))) continue; Mic m {id, L"Microphone"}; CoTaskMemFree (id); if (SUCCEEDED (d->OpenPropertyStore (STGM_READ, p.put ())) && SUCCEEDED (p->GetValue (PKEY_Device_FriendlyName, &q)) && q.vt == VT_LPWSTR) m.name = q.pwszVal; PropVariantClear (&q); v.push_back (std::move (m)); } return v;
}
static std::map<DWORD, std::pair<DWORD, std::wstring>> programs () // every program: what started it, and its name
{
	std::map<DWORD, std::pair<DWORD, std::wstring>> m; const HANDLE s = CreateToolhelp32Snapshot (TH32CS_SNAPPROCESS, 0); if (s == INVALID_HANDLE_VALUE) return m; PROCESSENTRY32W e {}; e.dwSize = sizeof e; for (BOOL ok = Process32FirstW (s, &e); ok; ok = Process32NextW (s, &e)) m[e.th32ProcessID] = {e.th32ParentProcessID, e.szExeFile}; CloseHandle (s); return m;
}
static std::set<DWORD> sounding () // the programs that have a place in Windows' mixer, on any speakers
{
	std::set<DWORD> v; Com<IMMDeviceEnumerator> e; Com<IMMDeviceCollection> c; UINT n = 0; if (FAILED (CoCreateInstance (__uuidof (MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof (IMMDeviceEnumerator), e.out ())) || FAILED (e->EnumAudioEndpoints (eRender, DEVICE_STATE_ACTIVE, c.put ()))) return v; c->GetCount (&n);
	for (UINT i = 0; i < n; i++) { Com<IMMDevice> d; Com<IAudioSessionManager2> m; Com<IAudioSessionEnumerator> s; int k = 0; if (FAILED (c->Item (i, d.put ())) || FAILED (d->Activate (__uuidof (IAudioSessionManager2), CLSCTX_ALL, nullptr, m.out ())) || FAILED (m->GetSessionEnumerator (s.put ())) || FAILED (s->GetCount (&k))) continue; for (int j = 0; j < k; j++) { Com<IAudioSessionControl> a; Com<IAudioSessionControl2> b; AudioSessionState st; DWORD id = 0; if (SUCCEEDED (s->GetSession (j, a.put ())) && SUCCEEDED (a.as (b)) && b->IsSystemSoundsSession () != S_OK && SUCCEEDED (b->GetState (&st)) && st != AudioSessionStateExpired && SUCCEEDED (b->GetProcessId (&id)) && id) v.insert (id); } } return v;
}
void Listener::mic (std::wstring id) { std::lock_guard l (lock); micId = std::move (id); }
void Listener::look () // who there is to listen to now
{
	std::wstring id; { std::lock_guard l (lock); id = micId; } const double now = clock (); std::vector<std::unique_ptr<Ear>> keep; const auto have = [&] (auto is, auto make) { for (auto& e : ears) if (e && is (*e)) { keep.push_back (std::move (e)); return; } keep.push_back (make ()); };
	have ([&] (Ear& e) { return e.mic && e.id == id; }, [&] { auto e = std::make_unique<Ear> (); e->mic = true; e->to = MIC; e->id = id; return e; });
	if (each)
	{
		const auto all = programs (); const auto who = sounding (); const DWORD me = GetCurrentProcessId (), game = gamePid; const auto under = [&] (DWORD p, auto is) { for (int i = 0; i < 32 && p; i++) { if (is (p)) return true; const auto a = all.find (p); if (a == all.end () || a->second.first == p) break; p = a->second.first; } return false; };
		for (const DWORD p : who)
		{
			const auto a = all.find (p); if (a == all.end () || under (p, [&] (DWORD q) { return q == me; }) || under (a->second.first, [&] (DWORD q) { return who.count (q) != 0; })) continue; // (one that's already heard through what started it)
			Channel c = channelOf (a->second.second); if (game) { if (under (p, [&] (DWORD q) { return q == game; })) c = GAME; else if (c == GAME) continue; }
			have ([&] (Ear& e) { return e.pid == p && e.to == c; }, [&] { auto e = std::make_unique<Ear> (); e->pid = p; e->to = c; return e; });
		}
	}
	else have ([] (Ear& e) { return e.all; }, [] { auto e = std::make_unique<Ear> (); e->all = true; return e; });
	ears = std::move (keep); for (auto& e : ears) if (!e->in && now >= e->tryAt) { e->tryAt = now + 3; if (!e->open () && e->pid && (e->why == E_NOTIMPL || e->why == E_NOINTERFACE || e->why == HRESULT_FROM_WIN32 (ERROR_NOT_FOUND) || e->why == HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND))) each = false; } // (Windows 10 before 2004)
}
Listener::Listener (std::function<double ()> c, Out o) : clock (std::move (c)), out (std::move (o)) { thread = std::thread ([this] { run (); }); }
Listener::~Listener () { quit = true; thread.join (); }
void Listener::run ()
{
	CoInitializeEx (nullptr, COINIT_MULTITHREADED); SetThreadPriority (GetCurrentThread (), THREAD_PRIORITY_HIGHEST); double lookAt = 0; int64_t at = -1; std::vector<float> each_[CHANNELS], mix (BLOCK * 2); for (auto& e : each_) e.resize (BLOCK * 2);
	while (!quit)
	{
		Sleep (10); if (!listening) { ears.clear (); at = -1; lookAt = 0; continue; } const double now = clock (); if (now >= lookAt) { look (); lookAt = clock () + 1; }
		for (auto& e : ears) if (e->in && !e->hear (clock (), pool[e->to])) { e->in = {}; e->client = {}; e->tryAt = 0; lookAt = 0; }
		const int64_t upTo = (int64_t)(clock () * 48000) - 9600; if (at < 0 || upTo - at > 96000) at = std::max<int64_t> (0, upTo) / (int64_t)BLOCK * (int64_t)BLOCK; // (a fifth of a second behind, so everything's in)
		for (; at + (int64_t)BLOCK <= upTo; at += (int64_t)BLOCK)
		{
			std::fill (mix.begin (), mix.end (), 0.f); const float* p[CHANNELS]; for (int c = 0; c < CHANNELS; c++) { auto& v = each_[c]; pool[c].take (at, v.data (), BLOCK); const float g = mute[c] ? 0 : loud[c].load (); float t = 0; for (auto& x : v) { x *= g; t = std::max (t, std::abs (x)); } if (t > top[c]) top[c] = t; if (!leave[c]) for (size_t i = 0; i < mix.size (); i++) mix[i] += v[i]; p[c] = v.data (); }
			for (auto& x : mix) if (std::abs (x) > 0.9f) x = std::copysign (0.9f + 0.1f * std::tanh ((std::abs (x) - 0.9f) * 10), x); // (too loud together: rounded off, not cut off)
			out (at, p, mix.data ());
		}
	}
	ears.clear (); CoUninitialize ();
}
} // namespace nabbed
