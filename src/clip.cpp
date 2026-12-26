#include "clip.h"
#include "encode.h"
#include <initguid.h>
#include <codecapi.h>
#include <mfapi.h>
#include <mferror.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <cstdio>
#include <algorithm>
#include <cstring>
#include <thread>

namespace nabbed
{
static constexpr int64_t SECOND = 10000000;

// ---------- Reading ----------
static Com<IMFSourceReader> reader (const fs::path& p) { Com<IMFSourceReader> r; if (startMedia ()) if (FAILED (MFCreateSourceReaderFromURL (p.c_str (), nullptr, r.put ()))) r = {}; return r; }
static std::vector<DWORD> streams (IMFSourceReader* r, const GUID& major) { std::vector<DWORD> v; Com<IMFMediaType> t; for (DWORD i = 0; SUCCEEDED (r->GetNativeMediaType (i, 0, t.put ())); i++) { GUID g {}; t->GetGUID (MF_MT_MAJOR_TYPE, &g); if (g == major) v.push_back (i); } return v; }
static void goTo (IMFSourceReader* r, double t) { PROPVARIANT q; PropVariantInit (&q); q.vt = VT_I8; q.hVal.QuadPart = (int64_t)(std::max (0.0, t) * SECOND); r->SetCurrentPosition (GUID_NULL, q); }
ClipInfo clipInfo (const fs::path& p)
{
	ClipInfo c; const auto r = reader (p); if (!r) return c; const auto v = streams (r.p, MFMediaType_Video); if (v.empty ()) return c; Com<IMFMediaType> t; r->GetNativeMediaType (v[0], 0, t.put ()); UINT32 w = 0, h = 0, a = 30, b = 1; MFGetAttributeSize (t.p, MF_MT_FRAME_SIZE, &w, &h); MFGetAttributeRatio (t.p, MF_MT_FRAME_RATE, &a, &b);
	MFVideoArea z {}; if (SUCCEEDED (t->GetBlob (MF_MT_MINIMUM_DISPLAY_APERTURE, (UINT8*)&z, sizeof z, nullptr)) && z.Area.cx > 0) { w = (UINT32)z.Area.cx; h = (UINT32)z.Area.cy; }
	PROPVARIANT q; PropVariantInit (&q); if (SUCCEEDED (r->GetPresentationAttribute ((DWORD)MF_SOURCE_READER_MEDIASOURCE, MF_PD_DURATION, &q))) c.length = (double)q.uhVal.QuadPart / SECOND; PropVariantClear (&q);
	c.w = (int)w; c.h = (int)h; const double f = b ? (double)a / b : 30; c.fps = f > 130 ? 0 : f > 100 ? 120 : f > 45 ? 60 : f > 27 ? 30 : std::clamp ((int)std::lround (f), 5, 30); if (!c.fps) { c.fps = std::min (240, (int)std::lround (f)); for (const int s : {144, 165, 170, 180, 200, 240}) if (std::abs (f - s) < s * 0.025) c.fps = s; } c.sounds = (int)streams (r.p, MFMediaType_Audio).size (); return c; // (one that skipped a few now and then isn't 59)
}
class Pictures // of a video, one after the other
{
public:
	Pictures (const fs::path& p, double from) : r (reader (p))
	{
		if (!r) return; const auto v = streams (r.p, MFMediaType_Video); if (v.empty ()) { r = {}; return; } at = v[0]; r->SetStreamSelection ((DWORD)MF_SOURCE_READER_ALL_STREAMS, FALSE); r->SetStreamSelection (at, TRUE);
		Com<IMFMediaType> t; MFCreateMediaType (t.put ()); t->SetGUID (MF_MT_MAJOR_TYPE, MFMediaType_Video); t->SetGUID (MF_MT_SUBTYPE, MFVideoFormat_NV12); if (FAILED (r->SetCurrentMediaType (at, nullptr, t.p))) { r = {}; return; } if (from > 0) goTo (r.p, from); shape (); fetch ();
	}
	explicit operator bool () const { return r && (now || next); }
	bool upTo (int64_t t) { bool changed = false; while (next && (nextAt <= t || !now)) { now = next; next = {}; changed = true; fetch (); } return changed; } // true: there's a new one to show
	bool see (const std::function<void (const uint8_t* y, const uint8_t* c, size_t stride)>& use) const
	{
		Com<IMFMediaBuffer> b; if (!now || FAILED (now->ConvertToContiguousBuffer (b.put ()))) return false; Com<IMF2DBuffer> two; BYTE* p = nullptr; LONG pitch = 0; if (SUCCEEDED (b.as (two)) && SUCCEEDED (two->Lock2D (&p, &pitch))) { use (p, p + (size_t)pitch * tall, (size_t)pitch); two->Unlock2D (); return true; }
		DWORD n = 0; if (FAILED (b->Lock (&p, nullptr, &n))) return false; const bool ok = n >= (size_t)wide * tall * 3 / 2; if (ok) use (p, p + (size_t)wide * tall, (size_t)wide); b->Unlock (); return ok;
	}
private:
	void shape () { Com<IMFMediaType> t; UINT32 w = 0, h = 0; if (SUCCEEDED (r->GetCurrentMediaType (at, t.put ()))) MFGetAttributeSize (t.p, MF_MT_FRAME_SIZE, &w, &h); wide = (int)w; tall = (int)h; }
	void fetch () { for (int tries = 0; tries < 10000; tries++) { DWORD f = 0; LONGLONG t = 0; Com<IMFSample> s; if (FAILED (r->ReadSample (at, 0, nullptr, &f, &t, s.put ())) || (f & (MF_SOURCE_READERF_ENDOFSTREAM | MF_SOURCE_READERF_ERROR))) return; if (f & MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED) shape (); if (s) { next = s; nextAt = t; return; } } }
	Com<IMFSourceReader> r; DWORD at = 0; Com<IMFSample> now, next; int64_t nextAt = 0; int wide = 0, tall = 0;
};
DEFINE_GUID (AAC_DECODER, 0x32d186a7, 0x218f, 0x4c75, 0x88, 0x76, 0xdd, 0x77, 0x27, 0x3a, 0x89, 0x99);
class Own // one sound out of a file with several, by its real place in it
{
public:
	static std::unique_ptr<Own> make (const fs::path& p, int track, int64_t from)
	{
		std::unique_ptr<Own> o (new Own); o->f = _wfopen (p.c_str (), L"rb"); if (!o->f || !startMedia ()) return nullptr; auto all = soundsIn (o->f); if (all.size () < 2 || (size_t)track >= all.size ()) return nullptr; o->h = std::move (all[(size_t)track]);
		if (FAILED (CoCreateInstance (AAC_DECODER, nullptr, CLSCTX_INPROC_SERVER, __uuidof (IMFTransform), o->t.out ()))) return nullptr; Com<IMFMediaType> in, out; if (FAILED (MFCreateMediaType (in.put ())) || FAILED (MFCreateMediaType (out.put ()))) return nullptr; Bytes u {0, 0, 0x29, 0, 0, 0, 0, 0, 0, 0, 0, 0}; u.insert (u.end (), o->h.aac.begin (), o->h.aac.end ());
		in->SetGUID (MF_MT_MAJOR_TYPE, MFMediaType_Audio); in->SetGUID (MF_MT_SUBTYPE, MFAudioFormat_AAC); in->SetUINT32 (MF_MT_AUDIO_SAMPLES_PER_SECOND, 48000); in->SetUINT32 (MF_MT_AUDIO_NUM_CHANNELS, 2); in->SetUINT32 (MF_MT_AAC_PAYLOAD_TYPE, 0); in->SetUINT32 (MF_MT_AAC_AUDIO_PROFILE_LEVEL_INDICATION, 0x29); in->SetBlob (MF_MT_USER_DATA, u.data (), (UINT32)u.size ());
		out->SetGUID (MF_MT_MAJOR_TYPE, MFMediaType_Audio); out->SetGUID (MF_MT_SUBTYPE, MFAudioFormat_PCM); out->SetUINT32 (MF_MT_AUDIO_BITS_PER_SAMPLE, 16); out->SetUINT32 (MF_MT_AUDIO_SAMPLES_PER_SECOND, 48000); out->SetUINT32 (MF_MT_AUDIO_NUM_CHANNELS, 2); out->SetUINT32 (MF_MT_AUDIO_BLOCK_ALIGNMENT, 4); out->SetUINT32 (MF_MT_AUDIO_AVG_BYTES_PER_SECOND, 192000);
		if (FAILED (o->t->SetInputType (0, in.p, 0)) || FAILED (o->t->SetOutputType (0, out.p, 0))) return nullptr; MFT_OUTPUT_STREAM_INFO s {}; o->t->GetOutputStreamInfo (0, &s); o->size = std::max<DWORD> (s.cbSize, 16384); o->t->ProcessMessage (MFT_MESSAGE_NOTIFY_BEGIN_STREAMING, 0); o->t->ProcessMessage (MFT_MESSAGE_NOTIFY_START_OF_STREAM, 0);
		while (o->at + 1 < o->h.pieces.size () && o->h.pieces[o->at + 1].when <= from - 4096) o->at++; return o; // (a few before, so the first one that counts is whole)
	}
	~Own () { if (f) fclose (f); }
	bool next (std::vector<int16_t>& d, int64_t& when)
	{
		for (;;)
		{
			MFT_OUTPUT_DATA_BUFFER o {}; DWORD st = 0; Com<IMFSample> s; Com<IMFMediaBuffer> m; if (FAILED (MFCreateSample (s.put ())) || FAILED (MFCreateMemoryBuffer (size, m.put ())) || FAILED (s->AddBuffer (m.p))) return false; o.pSample = s.p; const HRESULT hr = t->ProcessOutput (0, 1, &o, &st);
			if (SUCCEEDED (hr)) { LONGLONG q = 0; BYTE* p = nullptr; DWORD n = 0; s->GetSampleTime (&q); if (FAILED (m->Lock (&p, nullptr, &n))) return false; d.assign ((const int16_t*)p, (const int16_t*)p + n / 2); m->Unlock (); when = (q * 48 + 5000) / 10000; if (n) return true; continue; }
			if (hr != MF_E_TRANSFORM_NEED_MORE_INPUT || done) return false; if (at >= h.pieces.size ()) { done = true; t->ProcessMessage (MFT_MESSAGE_NOTIFY_END_OF_STREAM, 0); t->ProcessMessage (MFT_MESSAGE_COMMAND_DRAIN, 0); continue; }
			const auto& c = h.pieces[at++]; Com<IMFSample> i; Com<IMFMediaBuffer> b; BYTE* p = nullptr; if (_fseeki64 (f, (int64_t)c.at, SEEK_SET) || FAILED (MFCreateMemoryBuffer (std::max (1u, c.size), b.put ())) || FAILED (b->Lock (&p, nullptr, nullptr))) return false; const bool ok = fread (p, 1, c.size, f) == c.size; b->Unlock (); b->SetCurrentLength (c.size); if (!ok || FAILED (MFCreateSample (i.put ())) || FAILED (i->AddBuffer (b.p))) return false; i->SetSampleTime (c.when * 10000 / 48); i->SetSampleDuration (1024 * 10000 / 48); if (FAILED (t->ProcessInput (0, i.p, 0))) return false;
		}
	}
private:
	FILE* f = nullptr; Heard h; size_t at = 0; Com<IMFTransform> t; DWORD size = 0; bool done = false;
};
class Sounds // one sound of a video, a bit at a time
{
public:
	Sounds (const fs::path& p, int track, double from) : pos ((int64_t)std::llround (from * 48000))
	{
		own = Own::make (p, track, pos); if (own) return; r = reader (p); // (one sound, or a file from somewhere else)
		if (!r) return; const auto v = streams (r.p, MFMediaType_Audio); if ((size_t)track >= v.size ()) { r = {}; return; } at = v[(size_t)track]; r->SetStreamSelection ((DWORD)MF_SOURCE_READER_ALL_STREAMS, FALSE); r->SetStreamSelection (at, TRUE); Com<IMFMediaType> t; MFCreateMediaType (t.put ());
		t->SetGUID (MF_MT_MAJOR_TYPE, MFMediaType_Audio); t->SetGUID (MF_MT_SUBTYPE, MFAudioFormat_PCM); t->SetUINT32 (MF_MT_AUDIO_BITS_PER_SAMPLE, 16); t->SetUINT32 (MF_MT_AUDIO_SAMPLES_PER_SECOND, 48000); t->SetUINT32 (MF_MT_AUDIO_NUM_CHANNELS, 2); if (FAILED (r->SetCurrentMediaType (at, nullptr, t.p))) { r = {}; return; } if (from > 0) goTo (r.p, from);
	}
	void read (int16_t* o, size_t n) // silence where there isn't any
	{
		for (size_t i = 0; i < n;)
		{
			if (used >= have.size () / 2) { if (!fetch ()) { std::fill (o + i * 2, o + n * 2, (int16_t)0); pos += (int64_t)(n - i); return; } continue; }
			if (haveAt + (int64_t)used < pos) { used += (size_t)std::min<int64_t> (pos - haveAt - (int64_t)used, (int64_t)(have.size () / 2 - used)); continue; }
			const int64_t gap = haveAt + (int64_t)used - pos; if (gap > 240) { const size_t k = (size_t)std::min<int64_t> (gap, (int64_t)(n - i)); std::fill (o + i * 2, o + (i + k) * 2, (int16_t)0); i += k; pos += (int64_t)k; continue; }
			const size_t k = std::min (n - i, have.size () / 2 - used); std::copy_n (&have[used * 2], k * 2, o + i * 2); if (gap > 0) haveAt -= gap; used += k; i += k; pos += (int64_t)k;
		}
	}
private:
	bool fetch ()
	{
		if (own) { if (own->next (have, haveAt)) { used = 0; return true; } own.reset (); have.clear (); used = 0; return false; }
		while (r) { DWORD f = 0; LONGLONG t = 0; Com<IMFSample> s; if (FAILED (r->ReadSample (at, 0, nullptr, &f, &t, s.put ())) || (f & (MF_SOURCE_READERF_ENDOFSTREAM | MF_SOURCE_READERF_ERROR))) { r = {}; return false; } Com<IMFMediaBuffer> b; BYTE* d = nullptr; DWORD n = 0; if (!s || FAILED (s->ConvertToContiguousBuffer (b.put ())) || FAILED (b->Lock (&d, nullptr, &n))) continue; have.assign ((const int16_t*)d, (const int16_t*)d + n / 2); b->Unlock (); used = 0; haveAt = (t * 48 + 5000) / 10000; return true; } return false;
	}
	std::unique_ptr<Own> own; Com<IMFSourceReader> r; DWORD at = 0; std::vector<int16_t> have; size_t used = 0; int64_t haveAt = 0, pos;
};
Image frameAt (const fs::path& p, double t)
{
	const auto c = clipInfo (p); if (!c) return {}; Pictures s (p, t); if (!s) return {}; s.upTo ((int64_t)(t * SECOND)); Image o (c.w, c.h); const auto b = [] (int v) { return (uint32_t)std::clamp (v >> 8, 0, 255); };
	const bool ok = s.see ([&] (const uint8_t* Y, const uint8_t* C, size_t st) { for (int y = 0; y < c.h; y++) { const uint8_t *l = Y + (size_t)y * st, *q = C + (size_t)(y / 2) * st; for (int x = 0; x < c.w; x++) { const int k = (l[x] - 16) * 298 + 128, u = q[x & ~1] - 128, v = q[x | 1] - 128; o.at (x, y) = 0xFF000000u | b (k + 459 * v) << 16 | b (k - 55 * u - 136 * v) << 8 | b (k + 541 * u); } } }); return ok ? o : Image ();
}
std::vector<int16_t> soundOf (const fs::path& p, int track, double a, double b) { std::vector<int16_t> v ((size_t)std::max (0.0, (b - a) * 48000) * 2); Sounds s (p, track, a); s.read (v.data (), v.size () / 2); return v; }
bool splitSound (const fs::path& p, const fs::path& to, std::atomic<bool>& stop)
{
	const auto c = clipInfo (p); if (!c) return false; std::error_code no; fs::create_directories (to, no); std::vector<int16_t> d (9600 * 2);
	for (int i = 1; i < c.sounds; i++)
	{
		FILE* f = _wfopen ((to / (std::to_wstring (i) + L".wav")).c_str (), L"wb"); if (!f) return false; const int64_t n = (int64_t)(c.length * 48000); const uint32_t z = (uint32_t)(n * 4), head[] = {0x46464952, z + 36, 0x45564157, 0x20746D66, 16, 0x00020001, 48000, 192000, 0x00100004, 0x61746164, z}; fwrite (head, 4, 11, f); Sounds s (p, i, 0);
		for (int64_t k = 0; k < n && !stop; k += 9600) { const size_t m = (size_t)std::min<int64_t> (9600, n - k); s.read (d.data (), m); fwrite (d.data (), 4, m, f); } fclose (f); if (stop) return false;
	}
	return true;
}

// ---------- Writing ----------
struct Film { Com<IMFSinkWriter> w; DWORD video = 0, sound = 0; int64_t said = 0; bool bad = false; };
static bool give (Film& f, DWORD to, const void* d, size_t n, int64_t at, int64_t lasts)
{
	Com<IMFMediaBuffer> b; Com<IMFSample> s; BYTE* p = nullptr; if (f.bad || FAILED (MFCreateMemoryBuffer ((DWORD)n, b.put ())) || FAILED (b->Lock (&p, nullptr, nullptr))) return false; memcpy (p, d, n); b->Unlock (); b->SetCurrentLength ((DWORD)n);
	if (FAILED (MFCreateSample (s.put ())) || FAILED (s->AddBuffer (b.p))) return false; s->SetSampleTime (at); s->SetSampleDuration (lasts); if (FAILED (f.w->WriteSample (to, s.p))) f.bad = true; return !f.bad;
}
static std::unique_ptr<Film> film (const fs::path& to, const Plan& p)
{
	for (const bool card : {true, false}) // the graphics card's encoder, or Windows' own
	{
		auto f = std::make_unique<Film> (); Com<IMFAttributes> a; MFCreateAttributes (a.put (), 3); a->SetUINT32 (MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS, card); a->SetGUID (MF_TRANSCODE_CONTAINERTYPE, MFTranscodeContainerType_MPEG4); if (FAILED (MFCreateSinkWriterFromURL (to.c_str (), nullptr, a.p, f->w.put ()))) continue;
		Com<IMFMediaType> t[4]; for (auto& x : t) MFCreateMediaType (x.put ());
		for (int i = 0; i < 2; i++) { auto* v = t[i].p; v->SetGUID (MF_MT_MAJOR_TYPE, MFMediaType_Video); v->SetGUID (MF_MT_SUBTYPE, i ? MFVideoFormat_NV12 : MFVideoFormat_H264); v->SetUINT32 (MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive); MFSetAttributeSize (v, MF_MT_FRAME_SIZE, (UINT32)p.w, (UINT32)p.h); MFSetAttributeRatio (v, MF_MT_FRAME_RATE, (UINT32)p.fps, 1); MFSetAttributeRatio (v, MF_MT_PIXEL_ASPECT_RATIO, 1, 1); v->SetUINT32 (MF_MT_VIDEO_PRIMARIES, MFVideoPrimaries_BT709); v->SetUINT32 (MF_MT_TRANSFER_FUNCTION, MFVideoTransFunc_709); v->SetUINT32 (MF_MT_YUV_MATRIX, MFVideoTransferMatrix_BT709); v->SetUINT32 (MF_MT_VIDEO_NOMINAL_RANGE, MFNominalRange_16_235); }
		t[0]->SetUINT32 (MF_MT_AVG_BITRATE, (UINT32)p.bitrate); t[0]->SetUINT32 (MF_MT_MPEG2_PROFILE, eAVEncH264VProfile_High); t[1]->SetUINT32 (MF_MT_DEFAULT_STRIDE, (UINT32)p.w);
		for (int i = 2; i < 4; i++) { auto* v = t[i].p; v->SetGUID (MF_MT_MAJOR_TYPE, MFMediaType_Audio); v->SetUINT32 (MF_MT_AUDIO_BITS_PER_SAMPLE, 16); v->SetUINT32 (MF_MT_AUDIO_SAMPLES_PER_SECOND, 48000); v->SetUINT32 (MF_MT_AUDIO_NUM_CHANNELS, 2); } t[2]->SetGUID (MF_MT_SUBTYPE, MFAudioFormat_AAC); t[2]->SetUINT32 (MF_MT_AUDIO_AVG_BYTES_PER_SECOND, 20000); t[3]->SetGUID (MF_MT_SUBTYPE, MFAudioFormat_PCM); t[3]->SetUINT32 (MF_MT_AUDIO_BLOCK_ALIGNMENT, 4); t[3]->SetUINT32 (MF_MT_AUDIO_AVG_BYTES_PER_SECOND, 192000);
		if (SUCCEEDED (f->w->AddStream (t[0].p, &f->video)) && SUCCEEDED (f->w->SetInputMediaType (f->video, t[1].p, nullptr)) && SUCCEEDED (f->w->AddStream (t[2].p, &f->sound)) && SUCCEEDED (f->w->SetInputMediaType (f->sound, t[3].p, nullptr)) && SUCCEEDED (f->w->BeginWriting ())) return f;
	}
	return nullptr;
}
Plan planFor (int w, int h, int fps, double seconds, double mb, double now)
{
	Plan p {w, h, fps, (int)std::clamp (std::max (now, (double)w * h * fps * 0.09), 1e6, 8e7)}; if (mb <= 0) return p;
	const double room = mb * 1e6 * 8 * 0.94 / std::max (0.2, seconds) - 170000; p.bitrate = (int)std::clamp (room, 80000.0, (double)p.bitrate); const auto worth = [&] { return (double)p.bitrate / ((double)p.w * p.h * p.fps); };
	if (worth () < 0.05 && p.fps > 60) p.fps = 60; if (worth () < 0.05 && p.fps > 30) p.fps = 30;
	if (worth () < 0.035) { const double k = std::max (std::sqrt (worth () / 0.035), std::min (1.0, 320.0 / std::max (1, std::min (w, h)))); p.w = std::max (64, (int)(w * k) & ~1); p.h = std::max (64, (int)(h * k) & ~1); }
	if (worth () < 0.02 && p.fps > 15) p.fps = 15; return p;
}
Box cutOf (int w, int h, Cut c, double centre)
{
	int a = w, b = h; if (c == Cut::tall) a = std::min (w, h * 9 / 16); else if (c == Cut::square) a = std::min (w, h); if (c == Cut::tall && a == w) b = std::min (h, w * 16 / 9); if (c == Cut::square) b = std::min (h, a); a &= ~1; b &= ~1; return {std::clamp ((int)(centre * w) - a / 2, 0, w - a) & ~1, ((h - b) / 2) & ~1, a, b};
}
static void scalePlane (const uint8_t* s, size_t stride, int many, int sw, int sh, uint8_t* o, int w, int h) // many: values at each point. Every point is the average of what it covers, or between its neighbours where it's bigger
{
	struct Tap { int from; std::vector<int> k; }; const auto taps = [] (int in, int out) { std::vector<Tap> v ((size_t)out); const double r = (double)in / out, reach = std::max (1.0, r); for (int i = 0; i < out; i++) { const double c = (i + 0.5) * r - 0.5; const int a = (int)std::floor (c - reach + 1e-9) + 1, b = (int)std::ceil (c + reach - 1e-9) - 1; std::vector<double> q; double sum = 0; for (int x = a; x <= b; x++) { q.push_back (std::max (0.0, 1 - std::abs (x - c) / reach)); sum += q.back (); } Tap& t = v[(size_t)i]; t.from = a; int left = 16384; for (const double x : q) { t.k.push_back ((int)std::lround (x / sum * 16384)); left -= t.k.back (); } t.k[t.k.size () / 2] += left; } return v; };
	const auto tx = taps (sw, w), ty = taps (sh, h); std::vector<std::vector<uint16_t>> rows; std::vector<int> which; const size_t deep = ty[0].k.size () + 2; size_t most = deep; for (const auto& t : ty) most = std::max (most, t.k.size () + 1); rows.assign (most, std::vector<uint16_t> ((size_t)w * many)); which.assign (most, -1);
	const auto row = [&] (int y) -> const uint16_t* { y = std::clamp (y, 0, sh - 1); const size_t n = (size_t)y % most; if (which[n] != y) { which[n] = y; const uint8_t* p = s + (size_t)y * stride; uint16_t* q = rows[n].data (); for (int x = 0; x < w; x++) for (int m = 0; m < many; m++) { int64_t v = 0; int at = tx[(size_t)x].from; for (const int k : tx[(size_t)x].k) v += (int64_t)k * p[std::clamp (at++, 0, sw - 1) * many + m]; *q++ = (uint16_t)std::clamp<int64_t> (v >> 6, 0, 65535); } } return rows[n].data (); };
	std::vector<int64_t> sum ((size_t)w * many); for (int y = 0; y < h; y++) { std::fill (sum.begin (), sum.end (), (int64_t)1 << 21); int at = ty[(size_t)y].from; for (const int k : ty[(size_t)y].k) { const uint16_t* p = row (at++); for (size_t x = 0; x < sum.size (); x++) sum[x] += (int64_t)k * p[x]; } uint8_t* q = o + (size_t)y * w * many; for (size_t x = 0; x < sum.size (); x++) q[x] = (uint8_t)std::clamp<int64_t> (sum[x] >> 22, 0, 255); }
}
void scaleNv12 (const uint8_t* Y, const uint8_t* C, size_t st, Box b, int w, int h, std::vector<uint8_t>& out)
{
	out.resize ((size_t)w * h * 3 / 2); uint8_t* const c = out.data () + (size_t)w * h; const uint8_t *y0 = Y + (size_t)b.y * st + b.x, *c0 = C + (size_t)(b.y / 2) * st + b.x;
	if (b.w == w && b.h == h) { for (int y = 0; y < h; y++) memcpy (out.data () + (size_t)y * w, y0 + (size_t)y * st, (size_t)w); for (int y = 0; y < h / 2; y++) memcpy (c + (size_t)y * w, c0 + (size_t)y * st, (size_t)w); return; }
	std::thread other ([&] { scalePlane (c0, st, 2, b.w / 2, b.h / 2, c, w / 2, h / 2); }); scalePlane (y0, st, 1, b.w, b.h, out.data (), w, h); other.join ();
}
bool make (const Make& m, std::atomic<float>& part, std::atomic<bool>& stop, std::wstring& problem)
{
	struct In { fs::path from; ClipInfo c; double a, b; }; std::vector<In> in; double seconds = 0, bits = 0; std::error_code no; part = 0;
	for (const auto& p : m.parts) { In i {p.from, clipInfo (p.from), 0, 0}; if (!i.c) { problem = L"The clip couldn't be read."; return false; } i.a = std::clamp (p.a, 0.0, i.c.length); i.b = p.b > 0 ? std::clamp (p.b, i.a, i.c.length) : i.c.length; seconds += i.b - i.a; bits = std::max (bits, (double)fs::file_size (p.from, no) * 8 / i.c.length); in.push_back (std::move (i)); }
	if (in.empty () || seconds < 0.05) { problem = L"There's nothing left to save."; return false; } fs::create_directories (m.to.parent_path (), no); const auto size = [&] (const fs::path& p) { const auto n = fs::file_size (p, no); return no ? 0.0 : (double)n; };
	const bool plain = std::all_of (m.loud.begin (), m.loud.end (), [] (float f) { return std::abs (f - 1) < 0.01f; }); const auto& f0 = in[0];
	if (in.size () == 1 && f0.a < 0.02 && f0.b > f0.c.length - 0.05 && m.cut == Cut::wide && plain && (m.most <= 0 || size (f0.from) <= m.most * 1e6)) { if (CopyFileW (f0.from.c_str (), m.to.c_str (), FALSE)) { part = 1; return true; } problem = L"It couldn't be saved there."; return false; } // (exactly as it is)
	const Box shape = cutOf (f0.c.w, f0.c.h, m.cut, m.centre); double most = m.most;
	for (int tries = 0; tries < 4 && !stop; tries++)
	{
		Plan p = planFor (shape.w, shape.h, f0.c.fps, seconds, most, bits); auto f = film (m.to, p); if (!f && p.fps > 120) { p.fps = 120; f = film (m.to, p); } if (!f) { problem = L"Windows couldn't make the video. Some versions need the Media Feature Pack."; return false; }
		int64_t frame = 0; const int64_t all = std::max<int64_t> (1, (int64_t)std::ceil (seconds * p.fps - 0.01)); std::vector<uint8_t> yuv; std::vector<int16_t> d, one; std::vector<int> sum; bool ok = true; double before = 0;
		for (const auto& i : in)
		{
			Pictures v (i.from, i.a); ok = ok && (bool)v; if (!ok) break; std::vector<std::pair<std::unique_ptr<Sounds>, float>> s; if (plain || i.c.sounds < 2) s.push_back ({std::make_unique<Sounds> (i.from, 0, i.a), 1.f}); else for (int k = 1; k < i.c.sounds; k++) if (const float g = (size_t)k <= m.loud.size () ? m.loud[(size_t)k - 1] : 1; g > 0.004f) s.push_back ({std::make_unique<Sounds> (i.from, k, i.a), g});
			const int64_t to = &i == &in.back () ? all : std::min (all, (int64_t)std::llround ((before + i.b - i.a) * p.fps)); const Box c = cutOf (i.c.w, i.c.h, m.cut, m.centre); bool have = false;
			for (const int64_t first = frame; ok && frame < to && !stop; frame++)
			{
				if (v.upTo ((int64_t)((i.a + (double)(frame - first) / p.fps) * SECOND) + SECOND / 1000) || !have) { ok = v.see ([&] (const uint8_t* y, const uint8_t* q, size_t st) { scaleNv12 (y, q, st, c, p.w, p.h, yuv); }); have = true; if (!ok) break; } ok = give (*f, f->video, yuv.data (), yuv.size (), frame * SECOND / p.fps, SECOND / p.fps);
				const size_t n = (size_t)((frame + 1) * 48000 / p.fps - f->said); d.assign (n * 2, 0); sum.assign (n * 2, 0); one.resize (n * 2); for (auto& [r, g] : s) { r->read (one.data (), n); for (size_t k = 0; k < one.size (); k++) sum[k] += (int)std::lround ((float)one[k] * g); } for (size_t k = 0; k < d.size (); k++) d[k] = (int16_t)std::clamp (sum[k], -32768, 32767);
				ok = ok && give (*f, f->sound, d.data (), n * 4, f->said * SECOND / 48000, (int64_t)n * SECOND / 48000); f->said += (int64_t)n; part = (float)(frame + 1) / (float)all;
			}
			before += i.b - i.a; if (!ok || stop) break;
		}
		ok = ok && !stop && frame > 0 && SUCCEEDED (f->w->Finalize ()) && !f->bad; f.reset (); if (stop) break; if (!ok) { problem = L"The video couldn't be made. Is there room on the disk?"; break; } if (m.most <= 0 || size (m.to) <= m.most * 1e6) return true; most *= m.most * 1e6 / size (m.to) * 0.94;
	}
	if (!stop && problem.empty ()) problem = L"It couldn't be made that small. Try a shorter part."; fs::remove (m.to, no); return false;
}
} // namespace nabbed
