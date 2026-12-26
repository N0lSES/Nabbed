#include "encode_nv.h"
#include "../third_party/nvEncodeAPI.h"

namespace nabbed
{
void* Nv::start = nullptr;
struct Nv::Its { NV_ENCODE_API_FUNCTION_LIST f {}; void* session = nullptr; bool any = false; };
struct Nv::Slot { Com<ID3D11Texture2D> tex; void *known = nullptr, *mapped = nullptr, *bits = nullptr; int64_t n = 0; bool key = false; double at = 0; };

double now ();
void Nv::wrong (const wchar_t* what, int code) { { std::lock_guard l (lock); if (bad) return; why = std::wstring (what) + L" (" + std::to_wstring (code) + L") after " + std::to_wstring (got); bad = true; } wake.notify_all (); }
std::unique_ptr<Nv> Nv::make (const std::string& way, ID3D11Device* from, int w, int h, int fps, int bits, std::wstring& why)
{
	using Make = NVENCSTATUS (NVENCAPI*) (NV_ENCODE_API_FUNCTION_LIST*); using Newest = NVENCSTATUS (NVENCAPI*) (uint32_t*); auto make = (Make)start;
	if (!make)
	{
		static const HMODULE dll = LoadLibraryExW (L"nvEncodeAPI64.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32); if (!dll) { why = L"no driver for it"; return nullptr; } const auto newest = (Newest)(void*)GetProcAddress (dll, "NvEncodeAPIGetMaxSupportedVersion"); make = (Make)(void*)GetProcAddress (dll, "NvEncodeAPICreateInstance"); uint32_t v = 0;
		if (!newest || !make || newest (&v) != NV_ENC_SUCCESS || v < (NVENCAPI_MAJOR_VERSION << 4 | NVENCAPI_MINOR_VERSION)) { why = L"the driver is too old for it"; return nullptr; }
	}
	std::unique_ptr<Nv> p (new Nv); p->its = std::make_unique<Its> (); p->w = w; p->h = h; auto& f = p->its->f; f.version = NV_ENCODE_API_FUNCTION_LIST_VER; const auto no = [&] (const wchar_t* what, NVENCSTATUS s) { why = std::wstring (what) + L" (" + std::to_wstring ((int)s) + L")"; return nullptr; };
	p->change = Change::make (way, from, w, h, (int)MANY, why); if (!p->change) return nullptr; ID3D11Device* const dev = p->change->dev.p; const bool rgb = p->change->rgb; NVENCSTATUS s = make (&f); if (s != NV_ENC_SUCCESS) return no (L"its functions", s);
	{ NV_ENC_OPEN_ENCODE_SESSION_EX_PARAMS o {}; o.version = NV_ENC_OPEN_ENCODE_SESSION_EX_PARAMS_VER; o.device = dev; o.deviceType = NV_ENC_DEVICE_TYPE_DIRECTX; o.apiVersion = NVENCAPI_VERSION; s = f.nvEncOpenEncodeSessionEx (&o, &p->its->session); if (s != NV_ENC_SUCCESS) { if (p->its->session) f.nvEncDestroyEncoder (p->its->session); p->its->session = nullptr; return no (L"opening it", s); } }
	void* const e = p->its->session;
	// Quick before pretty: nothing that looks ahead or goes over a picture twice, as that's done by the part of the card the
	// game needs. What's left is a chip of its own.
	const double much = (double)w * h * fps; const GUID preset = much > 9e8 ? NV_ENC_PRESET_P1_GUID : much > 4.5e8 ? NV_ENC_PRESET_P3_GUID : NV_ENC_PRESET_P4_GUID; const auto tuning = NV_ENC_TUNING_INFO_HIGH_QUALITY;
	NV_ENC_PRESET_CONFIG c {}; c.version = NV_ENC_PRESET_CONFIG_VER; c.presetCfg.version = NV_ENC_CONFIG_VER; s = f.nvEncGetEncodePresetConfigEx (e, NV_ENC_CODEC_H264_GUID, preset, tuning, &c); if (s != NV_ENC_SUCCESS) return no (L"its settings", s);
	NV_ENC_CONFIG g = c.presetCfg; g.version = NV_ENC_CONFIG_VER; g.profileGUID = NV_ENC_H264_PROFILE_HIGH_GUID; g.gopLength = (uint32_t)fps; g.frameIntervalP = 1; // (a picture a second that can start a video: that's how closely a clip can be cut)
	auto& r = g.rcParams; r.rateControlMode = NV_ENC_PARAMS_RC_VBR; r.averageBitRate = (uint32_t)bits; r.maxBitRate = (uint32_t)std::min (bits * 1.5, 2e8); r.vbvBufferSize = (uint32_t)bits; r.vbvInitialDelay = 0; r.multiPass = NV_ENC_MULTI_PASS_DISABLED; r.enableLookahead = 0; r.lookaheadDepth = 0; r.enableAQ = 0; r.enableTemporalAQ = 0;
	auto& q = g.encodeCodecConfig.h264Config; q.idrPeriod = g.gopLength; q.repeatSPSPPS = 1; q.disableSPSPPS = 0; q.outputAUD = 0; q.sliceMode = 3; q.sliceModeData = 1; q.useBFramesAsRef = NV_ENC_BFRAME_REF_MODE_DISABLED; auto& u = q.h264VUIParameters; u.videoSignalTypePresentFlag = 1; u.videoFormat = 5; u.videoFullRangeFlag = 0; u.colourDescriptionPresentFlag = 1; u.colourPrimaries = u.transferCharacteristics = u.colourMatrix = 1; if (rgb) u.colourMatrix = 5; // (what the encoder turns them into by itself is BT.601)
	NV_ENC_INITIALIZE_PARAMS i {}; i.version = NV_ENC_INITIALIZE_PARAMS_VER; i.encodeGUID = NV_ENC_CODEC_H264_GUID; i.presetGUID = preset; i.tuningInfo = tuning; i.encodeWidth = i.maxEncodeWidth = i.darWidth = (uint32_t)w; i.encodeHeight = i.maxEncodeHeight = i.darHeight = (uint32_t)h; i.frameRateNum = (uint32_t)fps; i.frameRateDen = 1; i.enablePTD = 1; i.encodeConfig = &g;
	s = f.nvEncInitializeEncoder (e, &i); if (s != NV_ENC_SUCCESS) return no (L"starting it", s);
	for (int64_t k = 0; k < MANY; k++)
	{
		p->slots.emplace_back (); Slot& o = p->slots.back (); o.tex = p->change->to[(size_t)k];
		NV_ENC_REGISTER_RESOURCE a {}; a.version = NV_ENC_REGISTER_RESOURCE_VER; a.resourceType = NV_ENC_INPUT_RESOURCE_TYPE_DIRECTX; a.resourceToRegister = o.tex.p; a.width = (uint32_t)w; a.height = (uint32_t)h; a.bufferFormat = rgb ? NV_ENC_BUFFER_FORMAT_ARGB : NV_ENC_BUFFER_FORMAT_NV12; s = f.nvEncRegisterResource (e, &a); if (s != NV_ENC_SUCCESS) return no (L"showing it a picture", s); o.known = a.registeredResource;
		NV_ENC_CREATE_BITSTREAM_BUFFER b {}; b.version = NV_ENC_CREATE_BITSTREAM_BUFFER_VER; s = f.nvEncCreateBitstreamBuffer (e, &b); if (s != NV_ENC_SUCCESS) return no (L"room for what comes out", s); o.bits = b.bitstreamBuffer;
	}
	Nv* const n = p.get (); p->giving = std::thread ([n] { n->hand (); }); p->taking = std::thread ([n] { n->wait (); }); return p;
}
Nv::~Nv ()
{
	{ std::lock_guard l (lock); quit = true; } wake.notify_all (); if (giving.joinable ()) giving.join (); if (taking.joinable ()) taking.join (); if (!its || !its->session) return; auto& f = its->f; void* const e = its->session;
	if (its->any && !bad) { NV_ENC_PIC_PARAMS o {}; o.version = NV_ENC_PIC_PARAMS_VER; o.encodePicFlags = NV_ENC_PIC_FLAG_EOS; f.nvEncEncodePicture (e, &o); }
	for (auto& s : slots) { if (s.mapped) f.nvEncUnmapInputResource (e, s.mapped); if (s.known) f.nvEncUnregisterResource (e, s.known); if (s.bits) f.nvEncDestroyBitstreamBuffer (e, s.bits); } f.nvEncDestroyEncoder (e);
}
bool Nv::give (ID3D11Texture2D* picture, int64_t n, bool key)
{
	int64_t k; { std::lock_guard l (lock); if (bad || given - got >= MANY) return false; k = given % MANY; } const double t = now (); if (!change->go (picture, (int)k)) { wrong (L"changing a picture", 0); return false; } // (nobody else touches this one until it's counted)
	{ std::lock_guard l (lock); Slot& s = slots[(size_t)k]; s.n = n; s.key = key; s.at = t; took[0] += now () - t; given++; } wake.notify_all (); return true;
}
std::wstring Nv::times ()
{
	std::lock_guard l (lock); wchar_t t[200]; const double c = std::max (1, counted) / 1000.0; swprintf (t, 200, L"handing over %.1f, the card's work %.1f, letting the encoder see it %.1f, asking it %.1f, all of it %.0f and at most %.0f ms", took[0] / c, took[1] / c, took[2] / c, took[3] / c, took[4] / c, longest * 1000); for (auto& x : took) x = 0; longest = 0; counted = 0; return t;
}
std::vector<Nv::Out> Nv::take () { std::lock_guard l (lock); return std::exchange (ready, {}); }
void Nv::hand ()
{
	SetThreadPriority (GetCurrentThread (), THREAD_PRIORITY_HIGHEST); hurry (L"Capture"); auto& f = its->f; void* const e = its->session;
	for (;;)
	{
		int64_t k; { std::unique_lock l (lock); wake.wait (l, [this] { return quit || bad || sent < given; }); if (bad || sent == given) break; k = sent; } Slot& s = slots[(size_t)(k % MANY)]; // (when it's to stop, what's been drawn still goes)
		const double t0 = now (); if (!change->wait ((int)(k % MANY))) { wrong (L"waiting for the card", 0); break; } const double t1 = now ();
		NV_ENC_MAP_INPUT_RESOURCE m {}; m.version = NV_ENC_MAP_INPUT_RESOURCE_VER; m.registeredResource = s.known; NVENCSTATUS r = f.nvEncMapInputResource (e, &m); if (r != NV_ENC_SUCCESS) { wrong (L"giving it a picture", r); break; } s.mapped = m.mappedResource; const double t2 = now ();
		NV_ENC_PIC_PARAMS p {}; p.version = NV_ENC_PIC_PARAMS_VER; p.pictureStruct = NV_ENC_PIC_STRUCT_FRAME; p.inputBuffer = s.mapped; p.bufferFmt = m.mappedBufferFmt; p.inputWidth = p.inputPitch = (uint32_t)w; p.inputHeight = (uint32_t)h; p.outputBitstream = s.bits; p.inputTimeStamp = (uint64_t)s.n; p.frameIdx = (uint32_t)k; if (s.key) p.encodePicFlags = NV_ENC_PIC_FLAG_FORCEIDR | NV_ENC_PIC_FLAG_OUTPUT_SPSPPS;
		for (int tries = 0; (r = f.nvEncEncodePicture (e, &p)) == NV_ENC_ERR_ENCODER_BUSY && tries < 500 && !bad; tries++) Sleep (1); if (r != NV_ENC_SUCCESS) { wrong (L"packing a picture", r); break; }
		{ const double t3 = now (); std::lock_guard l (lock); its->any = true; sent++; took[1] += t1 - t0; took[2] += t2 - t1; took[3] += t3 - t2; } wake.notify_all ();
	}
	{ std::lock_guard l (lock); sentAll = true; } wake.notify_all ();
}
void Nv::wait ()
{
	SetThreadPriority (GetCurrentThread (), THREAD_PRIORITY_HIGHEST); hurry (L"Capture"); auto& f = its->f; void* const e = its->session;
	for (;;)
	{
		int64_t k; { std::unique_lock l (lock); wake.wait (l, [this] { return bad || sentAll || got < sent; }); if (bad || got == sent) break; k = got; } Slot& s = slots[(size_t)(k % MANY)];
		NV_ENC_LOCK_BITSTREAM b {}; b.version = NV_ENC_LOCK_BITSTREAM_VER; b.outputBitstream = s.bits; NVENCSTATUS r = f.nvEncLockBitstream (e, &b); if (r != NV_ENC_SUCCESS) { wrong (L"getting a picture back", r); break; } // (this is where the waiting is done)
		Out o; o.n = (int64_t)b.outputTimeStamp; o.data.assign ((const uint8_t*)b.bitstreamBufferPtr, (const uint8_t*)b.bitstreamBufferPtr + b.bitstreamSizeInBytes); f.nvEncUnlockBitstream (e, s.bits); r = f.nvEncUnmapInputResource (e, s.mapped); s.mapped = nullptr; if (r != NV_ENC_SUCCESS) { wrong (L"letting go of a picture", r); break; }
		std::lock_guard l (lock); ready.push_back (std::move (o)); got++; const double all = now () - s.at; took[4] += all; longest = std::max (longest, all); counted++;
	}
}
} // namespace nabbed
