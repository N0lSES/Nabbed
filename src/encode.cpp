#include "encode.h"
#include <initguid.h>
#include <codecapi.h>
#include <dxgi1_2.h>
#include <mfapi.h>
#include <mferror.h>
#include <strmif.h>
#include <thread>
#include <utility>
#ifdef __MINGW32__
__CRT_UUID_DECL (ICodecAPI, 0x901db4c7, 0x31ce, 0x41a2, 0x85, 0xdc, 0x8f, 0xa0, 0xbf, 0x41, 0xb8, 0xda)
#endif

namespace nabbed
{
static constexpr int64_t SECOND = 10000000;
DEFINE_GUID (AAC_ENCODER, 0x93AF0C51, 0x2275, 0x45d2, 0xA3, 0x5B, 0xF2, 0xBA, 0x21, 0xCA, 0xED, 0x00);
DEFINE_GUID (ADAPTER_LUID, 0x1d39518c, 0xe220, 0x4da8, 0xa0, 0x7f, 0xba, 0x17, 0x25, 0x52, 0xd6, 0xb1);
bool startMedia () { static const bool ok = SUCCEEDED (MFStartup (MF_VERSION, MFSTARTUP_LITE)); return ok; }

void toNv12 (const uint32_t* px, size_t stride, int w, int h, uint8_t* const Y) // brightness, and colour at half the size (BT.709)
{
	uint8_t* const C = Y + (size_t)w * h;
	const auto rows = [=] (int from, int to)
	{
		for (int y = from; y < to; y++) { const uint32_t* p = px + (size_t)y * stride; uint8_t* o = Y + (size_t)y * w; for (int x = 0; x < w; x++) { const uint32_t q = p[x]; o[x] = (uint8_t)((((q >> 16) & 255) * 47 + ((q >> 8) & 255) * 157 + (q & 255) * 16 + 128 + (16 << 8)) >> 8); } }
		for (int y = from; y < to; y += 2)
		{
			const uint32_t *p = px + (size_t)y * stride, *n = p + stride; uint8_t* o = C + (size_t)(y / 2) * w;
			for (int x = 0; x < w; x += 2) { const uint32_t a = p[x], b = p[x + 1], c = n[x], d = n[x + 1]; const int r = (int)(((a >> 16) & 255) + ((b >> 16) & 255) + ((c >> 16) & 255) + ((d >> 16) & 255)), g = (int)(((a >> 8) & 255) + ((b >> 8) & 255) + ((c >> 8) & 255) + ((d >> 8) & 255)), u = (int)((a & 255) + (b & 255) + (c & 255) + (d & 255)); o[x] = (uint8_t)((-26 * r - 86 * g + 112 * u + 512 + (128 << 10)) >> 10); o[x + 1] = (uint8_t)((112 * r - 102 * g - 10 * u + 512 + (128 << 10)) >> 10); }
		}
	};
	const int n = (size_t)w * h > 900000 ? (int)std::clamp (std::thread::hardware_concurrency () / 2, 1u, 4u) : 1; if (n == 1) { rows (0, h); return; }
	std::vector<std::thread> v; const int each = (h / n + 1) & ~1; for (int i = 0; i < n; i++) v.emplace_back (rows, std::min (h, i * each), i == n - 1 ? h : std::min (h, (i + 1) * each)); for (auto& t : v) t.join ();
}

// ---------- Pictures ----------
static Com<IMFMediaType> videoType (const GUID& kind, const Pack::Want& k)
{
	Com<IMFMediaType> t; if (FAILED (MFCreateMediaType (t.put ()))) return t;
	t->SetGUID (MF_MT_MAJOR_TYPE, MFMediaType_Video); t->SetGUID (MF_MT_SUBTYPE, kind); t->SetUINT32 (MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive); MFSetAttributeSize (t.p, MF_MT_FRAME_SIZE, (UINT32)k.w, (UINT32)k.h); MFSetAttributeRatio (t.p, MF_MT_FRAME_RATE, (UINT32)k.fps, 1); MFSetAttributeRatio (t.p, MF_MT_PIXEL_ASPECT_RATIO, 1, 1);
	t->SetUINT32 (MF_MT_VIDEO_PRIMARIES, MFVideoPrimaries_BT709); t->SetUINT32 (MF_MT_TRANSFER_FUNCTION, MFVideoTransFunc_709); t->SetUINT32 (MF_MT_YUV_MATRIX, MFVideoTransferMatrix_BT709); t->SetUINT32 (MF_MT_VIDEO_NOMINAL_RANGE, MFNominalRange_16_235); return t;
}
static std::vector<Com<IMFActivate>> encoders (ID3D11Device* dev, bool card)
{
	std::vector<Com<IMFActivate>> v; const MFT_REGISTER_TYPE_INFO in {MFMediaType_Video, MFVideoFormat_NV12}, out {MFMediaType_Video, MFVideoFormat_H264}; IMFActivate** a = nullptr; UINT32 n = 0; const UINT32 flags = (card ? MFT_ENUM_FLAG_HARDWARE : MFT_ENUM_FLAG_SYNCMFT) | MFT_ENUM_FLAG_SORTANDFILTER;
	if (card) // only those of the card the pictures are on
	{
		using F = HRESULT (STDAPICALLTYPE*) (GUID, UINT32, const MFT_REGISTER_TYPE_INFO*, const MFT_REGISTER_TYPE_INFO*, IMFAttributes*, IMFActivate***, UINT32*); static const auto f = (F)(void*)GetProcAddress (GetModuleHandleW (L"mfplat.dll"), "MFTEnum2");
		Com<IDXGIDevice> g; Com<IDXGIAdapter> ad; DXGI_ADAPTER_DESC d {}; Com<IMFAttributes> w; Com<ID3D11Device> keep; dev->AddRef (); keep.p = dev;
		if (f && SUCCEEDED (keep.as (g)) && SUCCEEDED (g->GetAdapter (ad.put ())) && SUCCEEDED (ad->GetDesc (&d)) && SUCCEEDED (MFCreateAttributes (w.put (), 1))) { w->SetBlob (ADAPTER_LUID, (const UINT8*)&d.AdapterLuid, sizeof (LUID)); if (FAILED (f (MFT_CATEGORY_VIDEO_ENCODER, flags, &in, &out, w.p, &a, &n))) n = 0; }
	}
	if (!n) { a = nullptr; if (FAILED (MFTEnumEx (MFT_CATEGORY_VIDEO_ENCODER, flags, &in, &out, &a, &n))) n = 0; }
	for (UINT32 i = 0; i < n; i++) { Com<IMFActivate> c; c.p = a[i]; v.push_back (std::move (c)); } if (a) CoTaskMemFree (a); return v;
}
std::wstring Pack::tried;
std::unique_ptr<Pack> Pack::with (ID3D11Device* dev, Want w, IMFTransform* t) { if (!startMedia ()) return nullptr; std::unique_ptr<Pack> p (new Pack); p->want = w; return p->start (dev, t) ? std::move (p) : nullptr; }
bool Pack::careful = true; // (tried the other way on a real card: with a heavy game beside it, it hardly got anything done)
void Pack::wrong (const wchar_t* what, HRESULT hr) { if (bad) return; wchar_t t[160]; swprintf (t, 160, L"%ls (%08lX) after %lld", what, (unsigned long)hr, (long long)made); why = t; bad = true; }
std::unique_ptr<Pack> Pack::make (ID3D11Device* dev, Want w, int skip)
{
	tried.clear (); if (!startMedia () || !dev) return nullptr;
	if (Com<IDXGIDevice> g; SUCCEEDED (dev->QueryInterface (__uuidof (IDXGIDevice), g.out ()))) // NVIDIA's is asked directly first
	{
		Com<IDXGIAdapter> ad; DXGI_ADAPTER_DESC d {}; if (SUCCEEDED (g->GetAdapter (ad.put ())) && SUCCEEDED (ad->GetDesc (&d)) && d.VendorId == 0x10DE) { std::wstring no; if (skip-- > 0) tried += L"NVIDIA directly left out; "; else if (auto p = direct (dev, w, no)) return p; else tried += L"NVIDIA directly: " + no + L"; "; }
	}
	for (const bool card : {true, false}) for (const auto& a : encoders (dev, card))
	{
		WCHAR n[256] = L""; a->GetString (MFT_FRIENDLY_NAME_Attribute, n, 256, nullptr); if (skip-- > 0) { tried += std::wstring (n) + L" left out; "; continue; } std::unique_ptr<Pack> p (new Pack); p->want = w; p->card = card; p->name = n; Com<IMFTransform> t; HRESULT hr = a->ActivateObject (__uuidof (IMFTransform), t.out ()); if (SUCCEEDED (hr) && p->start (dev, t.p)) return p;
		wchar_t c[12]; swprintf (c, 12, L"%08lX", (unsigned long)hr); tried += std::wstring (n) + L" wouldn't start " + (p->why.empty () ? std::wstring (c) : p->why) + L"; ";
	}
	return nullptr;
}
Pack::~Pack () { quit = true; if (thread.joinable ()) thread.join (); if (t) { t->ProcessMessage (MFT_MESSAGE_NOTIFY_END_OF_STREAM, 0); t->ProcessMessage (MFT_MESSAGE_COMMAND_FLUSH, 0); Com<IMFShutdown> s; if (SUCCEEDED (t.as (s))) s->Shutdown (); } }
bool Pack::changer () // the card turns the pictures into what the encoder eats, if it can
{
	const int w = want.w, h = want.h; D3D11_VIDEO_PROCESSOR_CONTENT_DESC c {}; c.InputFrameFormat = D3D11_VIDEO_FRAME_FORMAT_PROGRESSIVE; c.InputWidth = c.OutputWidth = (UINT)w; c.InputHeight = c.OutputHeight = (UINT)h; c.InputFrameRate = c.OutputFrameRate = {(UINT)want.fps, 1}; c.Usage = D3D11_VIDEO_USAGE_PLAYBACK_NORMAL; UINT can = 0;
	if (FAILED (dev.as (vd)) || FAILED (ctx.as (vc)) || FAILED (vd->CreateVideoProcessorEnumerator (&c, ve.put ())) || FAILED (ve->CheckVideoProcessorFormat (DXGI_FORMAT_NV12, &can)) || !(can & D3D11_VIDEO_PROCESSOR_FORMAT_SUPPORT_OUTPUT) || FAILED (vd->CreateVideoProcessor (ve.p, 0, vp.put ()))) return false;
	D3D11_VIDEO_PROCESSOR_COLOR_SPACE rgb {}, yuv {}; yuv.YCbCr_Matrix = 1; yuv.Nominal_Range = D3D11_VIDEO_PROCESSOR_NOMINAL_RANGE_16_235; rgb.Nominal_Range = D3D11_VIDEO_PROCESSOR_NOMINAL_RANGE_0_255; vc->VideoProcessorSetStreamColorSpace (vp.p, 0, &rgb); vc->VideoProcessorSetOutputColorSpace (vp.p, &yuv); vc->VideoProcessorSetStreamAutoProcessingMode (vp.p, 0, FALSE); return true;
}
bool Pack::change (ID3D11Texture2D* p, ID3D11VideoProcessorOutputView* to)
{
	if (!to && Nv::start) return true; // (the tests' own card, where Windows has none to change pictures with)
	auto& v = from[p]; if (!v) { D3D11_VIDEO_PROCESSOR_INPUT_VIEW_DESC d {}; d.ViewDimension = D3D11_VPIV_DIMENSION_TEXTURE2D; if (FAILED (vd->CreateVideoProcessorInputView (p, ve.p, &d, v.put ()))) return false; }
	D3D11_VIDEO_PROCESSOR_STREAM q {}; q.Enable = TRUE; q.pInputSurface = v.p; if (FAILED (vc->VideoProcessorBlt (vp.p, to, 0, 1, &q))) return false; ctx->Flush (); return true; // (off to the card now, not when there's enough of it to be worth the trip)
}
std::unique_ptr<Pack> Pack::direct (ID3D11Device* d, Want w, std::wstring& no)
{
	std::unique_ptr<Pack> p (new Pack); p->want = w; p->card = true; p->name = L"NVIDIA H.264, directly"; d->AddRef (); p->dev.p = d; d->GetImmediateContext (p->ctx.put ()); if (!p->changer () && !Nv::start) { no = L"the card can't change its pictures"; return nullptr; } p->nv = Nv::make (d, w.w, w.h, w.fps, w.bits, no); if (!p->nv) return nullptr;
	if (p->vp) for (auto* t : p->nv->pictures ()) { D3D11_VIDEO_PROCESSOR_OUTPUT_VIEW_DESC o {}; o.ViewDimension = D3D11_VPOV_DIMENSION_TEXTURE2D; if (FAILED (p->vd->CreateVideoProcessorOutputView (t, p->ve.p, &o, p->onto[t].put ()))) { no = L"its pictures can't be drawn on"; return nullptr; } } return p;
}
bool Pack::start (ID3D11Device* d, IMFTransform* x)
{
	d->AddRef (); dev.p = d; d->GetImmediateContext (ctx.put ()); x->AddRef (); t.p = x; const int w = want.w, h = want.h;
	{ Com<IMFAttributes> a; if (SUCCEEDED (t->GetAttributes (a.put ())) && a) { UINT32 async = 0; a->GetUINT32 (MF_TRANSFORM_ASYNC, &async); if (async) { a->SetUINT32 (MF_TRANSFORM_ASYNC_UNLOCK, TRUE); if (FAILED (t.as (events))) return false; } eager = async && !careful; if (!eager) a->SetUINT32 (MF_LOW_LATENCY, TRUE); } } // (a card does several at once if it's let)
	if (card && changer ())
	{
		D3D11_TEXTURE2D_DESC q {}; q.Width = (UINT)w; q.Height = (UINT)h; q.MipLevels = q.ArraySize = 1; q.Format = DXGI_FORMAT_NV12; q.SampleDesc.Count = 1; q.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_VIDEO_ENCODER;
		for (int i = 0; i < 24; i++) { Slot s; D3D11_VIDEO_PROCESSOR_OUTPUT_VIEW_DESC o {}; o.ViewDimension = D3D11_VPOV_DIMENSION_TEXTURE2D; if (FAILED (dev->CreateTexture2D (&q, nullptr, s.tex.put ()))) { q.BindFlags = D3D11_BIND_RENDER_TARGET; if (FAILED (dev->CreateTexture2D (&q, nullptr, s.tex.put ()))) break; } if (FAILED (vd->CreateVideoProcessorOutputView (s.tex.p, ve.p, &o, s.view.put ()))) break; s.tex->SetEvictionPriority (DXGI_RESOURCE_PRIORITY_MAXIMUM); slots.push_back (std::move (s)); }
		if (slots.size () < 24) { slots.clear (); vp = {}; }
	}
	if (card) { UINT token = 0; if (FAILED (MFCreateDXGIDeviceManager (&token, manager.put ())) || FAILED (manager->ResetDevice (dev.p, token))) return false; if (FAILED (t->ProcessMessage (MFT_MESSAGE_SET_D3D_MANAGER, (ULONG_PTR)manager.p))) { slots.clear (); vp = {}; } }
	const auto o = videoType (MFVideoFormat_H264, want), i = videoType (MFVideoFormat_NV12, want); if (!o || !i) return false; o->SetUINT32 (MF_MT_AVG_BITRATE, (UINT32)want.bits); o->SetUINT32 (MF_MT_MPEG2_PROFILE, eAVEncH264VProfile_High); o->SetUINT32 (MF_MT_MAX_KEYFRAME_SPACING, (UINT32)want.fps); i->SetUINT32 (MF_MT_DEFAULT_STRIDE, (UINT32)w);
	const auto tune = [&]
	{
		Com<ICodecAPI> k; if (FAILED (t.as (k))) return; const auto set = [&] (const GUID& g, UINT32 v) { VARIANT q; VariantInit (&q); q.vt = VT_UI4; q.ulVal = v; k->SetValue (&g, &q); }; VARIANT yes; VariantInit (&yes); yes.vt = VT_BOOL; yes.boolVal = VARIANT_TRUE;
		set (CODECAPI_AVEncCommonRateControlMode, eAVEncCommonRateControlMode_PeakConstrainedVBR); set (CODECAPI_AVEncCommonMeanBitRate, (UINT32)want.bits); set (CODECAPI_AVEncCommonMaxBitRate, (UINT32)std::min (want.bits * 1.5, 2e8)); set (CODECAPI_AVEncMPVGOPSize, (UINT32)want.fps); set (CODECAPI_AVEncMPVDefaultBPictureCount, 0); if (!eager) k->SetValue (&CODECAPI_AVLowLatencyMode, &yes); // (a picture a second that can start a video: that's how closely a clip can be cut)
	};
	if (!card) { Com<ICodecAPI> k; VARIANT q; VariantInit (&q); q.vt = VT_UI4; q.ulVal = 0; if (SUCCEEDED (t.as (k))) k->SetValue (&CODECAPI_AVEncCommonQualityVsSpeed, &q); } // (by the processor: quick before pretty, as a game needs it more)
	tune (); HRESULT hr = t->SetOutputType (0, o.p, 0); if (SUCCEEDED (hr)) hr = t->SetInputType (0, i.p, 0); if (FAILED (hr)) { wrong (L"the format", hr); return false; } tune ();
	MFT_OUTPUT_STREAM_INFO s {}; if (FAILED (t->GetOutputStreamInfo (0, &s))) return false; own = (s.dwFlags & (MFT_OUTPUT_STREAM_PROVIDES_SAMPLES | MFT_OUTPUT_STREAM_CAN_PROVIDE_SAMPLES)) != 0; size = std::max<DWORD> (s.cbSize, (DWORD)(w * h * 3 / 2));
	if (FAILED (t->ProcessMessage (MFT_MESSAGE_NOTIFY_BEGIN_STREAMING, 0)) || FAILED (t->ProcessMessage (MFT_MESSAGE_NOTIFY_START_OF_STREAM, 0))) return false; if (events) thread = std::thread ([this] { feed (); }); return true;
}
Com<IMFSample> Pack::sample (ID3D11Texture2D* p)
{
	Com<IMFSample> s; Com<IMFMediaBuffer> b; const int w = want.w, h = want.h;
	if (vp)
	{
		Slot& o = slots[at++ % slots.size ()]; if (!change (p, o.view.p)) return s;
		if (FAILED (MFCreateDXGISurfaceBuffer (__uuidof (ID3D11Texture2D), o.tex.p, 0, FALSE, b.put ()))) return s; Com<IMF2DBuffer> two; DWORD n = (DWORD)(w * h * 3 / 2); if (SUCCEEDED (b.as (two))) two->GetContiguousLength (&n); b->SetCurrentLength (n);
	}
	else // by hand
	{
		if (!read) { D3D11_TEXTURE2D_DESC d {}; p->GetDesc (&d); d.Usage = D3D11_USAGE_STAGING; d.BindFlags = d.MiscFlags = 0; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ; if (FAILED (dev->CreateTexture2D (&d, nullptr, read.put ()))) return s; }
		ctx->CopyResource (read.p, p); D3D11_MAPPED_SUBRESOURCE m {}; const DWORD n = (DWORD)(w * h * 3 / 2); BYTE* d = nullptr; if (FAILED (ctx->Map (read.p, 0, D3D11_MAP_READ, 0, &m))) return s;
		if (SUCCEEDED (MFCreateMemoryBuffer (n, b.put ())) && SUCCEEDED (b->Lock (&d, nullptr, nullptr))) { toNv12 ((const uint32_t*)m.pData, m.RowPitch / 4, w, h, d); b->Unlock (); b->SetCurrentLength (n); } else b = {}; ctx->Unmap (read.p, 0); if (!b) return s;
	}
	if (FAILED (MFCreateSample (s.put ())) || FAILED (s->AddBuffer (b.p))) return {}; return s;
}
bool Pack::give (ID3D11Texture2D* p, int64_t n)
{
	if (nv)
	{
		if (bad || nv->broken ()) return false; auto* const t = nv->room (); if (!t) return false; if (!change (p, onto[t].p)) { wrong (L"changing a picture", dev->GetDeviceRemovedReason ()); return false; } nv->give (n, wantKey.exchange (false)); given++; return true;
	}
	if (!events) pump (); { std::lock_guard l (lock); if (bad || waiting.size () >= (events ? 16u : 8u)) return false; } auto s = sample (p); if (!s) { wrong (L"changing a picture", dev->GetDeviceRemovedReason ()); return false; }
	s->SetSampleTime (n * SECOND / want.fps); s->SetSampleDuration (SECOND / want.fps); { std::lock_guard l (lock); waiting.push_back ({std::move (s), n}); } given++; if (!events) pump (); return true;
}
void Pack::feed ()
{
	CoInitializeEx (nullptr, COINIT_MULTITHREADED); SetThreadPriority (GetCurrentThread (), THREAD_PRIORITY_HIGHEST); hurry (L"Capture"); HANDLE timer = CreateWaitableTimerExW (nullptr, nullptr, 2 /* high resolution */, TIMER_ALL_ACCESS); if (!timer) timer = CreateWaitableTimerW (nullptr, FALSE, nullptr);
	while (!quit && !bad) { pump (); LARGE_INTEGER w; w.QuadPart = -10000; if (timer && SetWaitableTimer (timer, &w, 0, nullptr, nullptr, FALSE)) WaitForSingleObject (timer, 20); else Sleep (1); } // (a thousand times a second: it's only a question)
	if (timer) CloseHandle (timer); CoUninitialize ();
}
void Pack::pump ()
{
	const auto in = [&]
	{
		if (wantKey) { Com<ICodecAPI> k; VARIANT q; VariantInit (&q); q.vt = VT_UI4; q.ulVal = 1; if (SUCCEEDED (t.as (k))) k->SetValue (&CODECAPI_AVEncVideoForceKeyFrame, &q); wantKey = false; }
		Com<IMFSample> next; { std::lock_guard l (lock); next = waiting.front ().first; } const HRESULT hr = t->ProcessInput (0, next.p, 0); if (hr == MF_E_NOTACCEPTING) return false; if (FAILED (hr)) { wrong (L"taking a picture", hr); return false; } std::lock_guard l (lock); waiting.pop_front (); return true;
	};
	const auto some = [&] { std::lock_guard l (lock); return !waiting.empty (); };
	if (!events) { while (some () && !bad) { const bool took = in (); while (!bad && out ()) {} if (!took) break; } return; }
	for (int i = 0; i < 64 && !bad; i++) { Com<IMFMediaEvent> e; MediaEventType k = MEUnknown; if (FAILED (events->GetEvent (MF_EVENT_FLAG_NO_WAIT, e.put ()))) break; e->GetType (&k); if (k == METransformNeedInput) needs++; else if (k == METransformHaveOutput) out (); else if (k == MEError) { HRESULT hr = S_OK; e->GetStatus (&hr); wrong (L"it said so", hr); } }
	while (needs > 0 && some () && !bad) if (in ()) needs--; else break;
}
bool Pack::out ()
{
	for (int tries = 0; tries < 3; tries++)
	{
		MFT_OUTPUT_DATA_BUFFER b {}; DWORD st = 0; Com<IMFSample> s; Com<IMFMediaBuffer> m; if (!own) { if (FAILED (MFCreateSample (s.put ())) || FAILED (MFCreateMemoryBuffer (size, m.put ())) || FAILED (s->AddBuffer (m.p))) { bad = true; return false; } b.pSample = s.p; }
		const HRESULT hr = t->ProcessOutput (0, 1, &b, &st); if (own) s.p = b.pSample; if (b.pEvents) b.pEvents->Release (); if (hr == MF_E_TRANSFORM_NEED_MORE_INPUT) return false;
		if (hr == MF_E_TRANSFORM_STREAM_CHANGE) { Com<IMFMediaType> q; if (FAILED (t->GetOutputAvailableType (0, 0, q.put ())) || FAILED (t->SetOutputType (0, q.p, 0))) { wrong (L"a new format", hr); return false; } if (events) return true; continue; } // (one on a card says when it has something: asking sooner is an error)
		if (FAILED (hr)) { wrong (L"giving a picture", hr); return false; } if (!s) return false;
		Com<IMFMediaBuffer> all; BYTE* d = nullptr; DWORD n = 0; LONGLONG when = 0; s->GetSampleTime (&when); if (FAILED (s->ConvertToContiguousBuffer (all.put ())) || FAILED (all->Lock (&d, nullptr, &n))) { bad = true; return false; }
		Packet p; Bytes a, c; auto v = std::make_shared<Bytes> (unpackPicture (d, n, a, c, p.key)); all->Unlock ();
		if (sps.empty () && !a.empty () && !c.empty ()) { sps = a; pps = c; } // (once: another thread reads them after the first picture)
		if (sps.empty ()) { Com<IMFMediaType> q; UINT32 k = 0; if (SUCCEEDED (t->GetOutputCurrentType (0, q.put ())) && SUCCEEDED (q->GetBlobSize (MF_MT_MPEG_SEQUENCE_HEADER, &k)) && k) { Bytes h (k); bool no = false; q->GetBlob (MF_MT_MPEG_SEQUENCE_HEADER, h.data (), k, nullptr); unpackPicture (h.data (), k, sps, pps, no); } }
		const int64_t f = (when * want.fps + SECOND / 2) / SECOND; made++; if (v->empty ()) return true; if (f <= last) { if (eager) careful = again = true; wrong (L"pictures out of order", S_OK); return false; } last = f; p.data = std::move (v); p.at = f * 90000 / want.fps; std::lock_guard l (lock); ready.push_back (std::move (p)); return true;
	}
	return false;
}
std::vector<Packet> Pack::take ()
{
	if (nv)
	{
		std::vector<Packet> v; for (auto& o : nv->take ()) { Packet p; Bytes a, c; auto d = std::make_shared<Bytes> (unpackPicture (o.data.data (), o.data.size (), a, c, p.key)); if (sps.empty () && !a.empty () && !c.empty ()) { sps = a; pps = c; } made++; if (d->empty ()) continue; if (o.n <= last) { wrong (L"pictures out of order", S_OK); break; } last = o.n; p.data = std::move (d); p.at = o.n * 90000 / want.fps; v.push_back (std::move (p)); } return v;
	}
	if (!events) pump (); std::lock_guard l (lock); return std::exchange (ready, {});
}

// ---------- Sound ----------
std::unique_ptr<Voice> Voice::make (int bits)
{
	if (!startMedia ()) return nullptr; std::unique_ptr<Voice> v (new Voice); if (FAILED (CoCreateInstance (AAC_ENCODER, nullptr, CLSCTX_INPROC_SERVER, __uuidof (IMFTransform), v->t.out ()))) return nullptr; Com<IMFMediaType> o, p; if (FAILED (MFCreateMediaType (o.put ())) || FAILED (MFCreateMediaType (p.put ()))) return nullptr;
	for (auto* t : {o.p, p.p}) { t->SetGUID (MF_MT_MAJOR_TYPE, MFMediaType_Audio); t->SetUINT32 (MF_MT_AUDIO_BITS_PER_SAMPLE, 16); t->SetUINT32 (MF_MT_AUDIO_SAMPLES_PER_SECOND, 48000); t->SetUINT32 (MF_MT_AUDIO_NUM_CHANNELS, 2); }
	o->SetGUID (MF_MT_SUBTYPE, MFAudioFormat_AAC); o->SetUINT32 (MF_MT_AUDIO_AVG_BYTES_PER_SECOND, (UINT32)bits / 8); o->SetUINT32 (MF_MT_AAC_PAYLOAD_TYPE, 0); p->SetGUID (MF_MT_SUBTYPE, MFAudioFormat_PCM); p->SetUINT32 (MF_MT_AUDIO_BLOCK_ALIGNMENT, 4); p->SetUINT32 (MF_MT_AUDIO_AVG_BYTES_PER_SECOND, 192000);
	if (FAILED (v->t->SetInputType (0, p.p, 0)) || FAILED (v->t->SetOutputType (0, o.p, 0))) return nullptr; MFT_OUTPUT_STREAM_INFO s {}; v->t->GetOutputStreamInfo (0, &s); v->size = std::max<DWORD> (s.cbSize, 8192); v->t->ProcessMessage (MFT_MESSAGE_NOTIFY_BEGIN_STREAMING, 0); v->t->ProcessMessage (MFT_MESSAGE_NOTIFY_START_OF_STREAM, 0); return v;
}
std::vector<Bytes> Voice::give (const int16_t* d, size_t n)
{
	std::vector<Bytes> r; Com<IMFSample> s; Com<IMFMediaBuffer> b; BYTE* p = nullptr; if (FAILED (MFCreateMemoryBuffer ((DWORD)n * 4, b.put ())) || FAILED (b->Lock (&p, nullptr, nullptr))) return r; memcpy (p, d, n * 4); b->Unlock (); b->SetCurrentLength ((DWORD)n * 4); if (FAILED (MFCreateSample (s.put ())) || FAILED (s->AddBuffer (b.p))) return r;
	s->SetSampleTime (at * SECOND / 48000); s->SetSampleDuration ((int64_t)n * SECOND / 48000); at += (int64_t)n; if (FAILED (t->ProcessInput (0, s.p, 0))) return r;
	for (;;)
	{
		MFT_OUTPUT_DATA_BUFFER o {}; DWORD st = 0; Com<IMFSample> q; Com<IMFMediaBuffer> m; if (FAILED (MFCreateSample (q.put ())) || FAILED (MFCreateMemoryBuffer (size, m.put ())) || FAILED (q->AddBuffer (m.p))) return r; o.pSample = q.p; if (FAILED (t->ProcessOutput (0, 1, &o, &st))) return r;
		DWORD k = 0; if (SUCCEEDED (m->Lock (&p, nullptr, &k))) { if (k) r.emplace_back (p, p + k); m->Unlock (); }
	}
}
} // namespace nabbed
