#include "change.h"
#include <d3d10.h>
#include <d3d11_4.h>
#include <d3dcompiler.h>
#include <dxgi1_2.h>
#include <map>

namespace nabbed
{
// BT.709, 16 to 235. A colour is for four points, and belongs beside the left two: two looks, each between two columns, make 1 2 1
static const char* const SHADERS = R"(
Texture2D<float4> t : register (t0); SamplerState s : register (s0);
float light (float3 c) { return dot (c, float3 (0.182586, 0.614231, 0.062007)) + 0.062745; }
float2 tint (float3 c) { return float2 (dot (c, float3 (-0.100644, -0.338572, 0.439216)), dot (c, float3 (0.439216, -0.398942, -0.040274))) + 0.501961; }
float3 four (uint2 p) { uint w, h; t.GetDimensions (w, h); float2 z = float2 (w, h), a = float2 (p) * 2 + float2 (0, 1); return (t.SampleLevel (s, a / z, 0).rgb + t.SampleLevel (s, (a + float2 (1, 0)) / z, 0).rgb) / 2; }
float4 v (uint i : SV_VertexID) : SV_Position { return float4 (float (i & 1) * 4 - 1, 1 - float (i >> 1) * 4, 0, 1); }
float y (float4 p : SV_Position) : SV_Target { return light (t.Load (int3 (p.xy, 0)).rgb); }
float2 c (float4 p : SV_Position) : SV_Target { return tint (four (uint2 (p.xy))); }
)";
static Com<ID3DBlob> compiled (const char* what, const char* as)
{
	static const auto f = (pD3DCompile)(void*)GetProcAddress (LoadLibraryExW (L"d3dcompiler_47.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32), "D3DCompile"); Com<ID3DBlob> b, e; if (f) f (SHADERS, strlen (SHADERS), nullptr, nullptr, nullptr, what, as, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, b.put (), e.put ()); return b;
}
static Com<ID3D11Texture2D> room (ID3D11Device* d, int w, int h, DXGI_FORMAT f, UINT bind, UINT misc = 0)
{
	Com<ID3D11Texture2D> t; D3D11_TEXTURE2D_DESC q {}; q.Width = (UINT)w; q.Height = (UINT)h; q.MipLevels = q.ArraySize = 1; q.Format = f; q.SampleDesc.Count = 1; q.BindFlags = bind; q.MiscFlags = misc; if (SUCCEEDED (d->CreateTexture2D (&q, nullptr, t.put ()))) t->SetEvictionPriority (DXGI_RESOURCE_PRIORITY_MAXIMUM); return t; // (a game that fills the card's memory doesn't get this out of it)
}
struct Held3d { ID3D10Multithread* m; explicit Held3d (ID3D10Multithread* a) : m (a) { if (m) m->Enter (); } ~Held3d () { if (m) m->Leave (); } }; // several calls that belong together
struct Done // tells when the card has got as far as this
{
	Com<ID3D11Fence> f; Com<ID3D11DeviceContext4> c; std::vector<HANDLE> ev; UINT64 n = 0;
	bool start (ID3D11Device* d, ID3D11DeviceContext* x, int many) { Com<ID3D11Device5> q; if (FAILED (d->QueryInterface (__uuidof (ID3D11Device5), q.out ())) || FAILED (x->QueryInterface (__uuidof (ID3D11DeviceContext4), c.out ())) || FAILED (q->CreateFence (0, D3D11_FENCE_FLAG_NONE, __uuidof (ID3D11Fence), f.out ()))) return false; for (int i = 0; i < many; i++) ev.push_back (CreateEventW (nullptr, FALSE, FALSE, nullptr)); return true; }
	bool mark (int k) { n++; ResetEvent (ev[(size_t)k]); return SUCCEEDED (c->Signal (f.p, n)) && SUCCEEDED (f->SetEventOnCompletion (n, ev[(size_t)k])); }
	// A game that's loading can keep the card to itself for seven seconds or more. What was asked for still gets done after, so it's worth the wait: starting over takes longer, and loses more
	bool wait (int k, ID3D11Device* d) const { for (int i = 0; i < 30; i++) { if (WaitForSingleObject (ev[(size_t)k], 500) == WAIT_OBJECT_0) return true; if (FAILED (d->GetDeviceRemovedReason ())) return false; } return false; }
	~Done () { for (const HANDLE h : ev) CloseHandle (h); }
};

class Drawn final : public Change // shader
{
public:
	Com<ID3D11Device> main; Com<ID3D11DeviceContext> ctx; Com<ID3D10Multithread> held; Com<ID3D11VertexShader> v; Com<ID3D11PixelShader> y, c; Com<ID3D11SamplerState> s; std::vector<Com<ID3D11RenderTargetView>> ys, cs; std::map<ID3D11Texture2D*, Com<ID3D11ShaderResourceView>> from; int w = 0, h = 0; Done done;
	bool shaders (ID3D11Device* d, int a, int b)
	{
		w = a; h = b; d->AddRef (); main.p = d; d->GetImmediateContext (ctx.put ()); main.as (held); const auto p = compiled ("v", "vs_5_0"), q = compiled ("y", "ps_5_0"), r = compiled ("c", "ps_5_0"); D3D11_SAMPLER_DESC z {}; z.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR; z.AddressU = z.AddressV = z.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP; z.MaxLOD = D3D11_FLOAT32_MAX;
		return p && q && r && SUCCEEDED (d->CreateVertexShader (p->GetBufferPointer (), p->GetBufferSize (), nullptr, v.put ())) && SUCCEEDED (d->CreatePixelShader (q->GetBufferPointer (), q->GetBufferSize (), nullptr, y.put ())) && SUCCEEDED (d->CreatePixelShader (r->GetBufferPointer (), r->GetBufferSize (), nullptr, c.put ())) && SUCCEEDED (d->CreateSamplerState (&z, s.put ()));
	}
	bool onto (ID3D11Texture2D* t)
	{
		Com<ID3D11RenderTargetView> a, b; D3D11_RENDER_TARGET_VIEW_DESC q {}; q.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D; q.Format = DXGI_FORMAT_R8_UNORM; if (FAILED (main->CreateRenderTargetView (t, &q, a.put ()))) return false; q.Format = DXGI_FORMAT_R8G8_UNORM; if (FAILED (main->CreateRenderTargetView (t, &q, b.put ()))) return false; ys.push_back (std::move (a)); cs.push_back (std::move (b)); return true;
	}
	bool draw (ID3D11Texture2D* p, int k)
	{
		if (from.size () > 16) from.clear (); auto& in = from[p]; if (!in && FAILED (main->CreateShaderResourceView (p, nullptr, in.put ()))) return false;
		ctx->ClearState (); ctx->IASetPrimitiveTopology (D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST); ctx->VSSetShader (v.p, nullptr, 0); ctx->PSSetShaderResources (0, 1, &in.p); ctx->PSSetSamplers (0, 1, &s.p);
		for (int half = 1; half < 3; half++) { ID3D11RenderTargetView* const t = (half == 1 ? ys : cs)[(size_t)k].p; const D3D11_VIEWPORT at {0, 0, (float)(w / half), (float)(h / half), 0, 1}; ctx->OMSetRenderTargets (1, &t, nullptr); ctx->RSSetViewports (1, &at); ctx->PSSetShader (half == 1 ? y.p : c.p, nullptr, 0); ctx->Draw (3, 0); } ctx->ClearState (); return true;
	}
	bool start (ID3D11Device* d, int a, int b, int many, std::wstring& why)
	{
		if (!shaders (d, a, b)) { why = L"its shaders"; return false; } if (!done.start (d, ctx.p, many)) { why = L"this Windows is too old for it"; return false; } dev = main; for (int i = 0; i < many; i++) { auto t = room (d, w, h, DXGI_FORMAT_NV12, D3D11_BIND_RENDER_TARGET); if (!t || !onto (t.p)) { why = L"its pictures can't be drawn on"; return false; } to.push_back (std::move (t)); } return true;
	}
	bool go (ID3D11Texture2D* p, int k) override { const Held3d l (held.p); if (!draw (p, k) || !done.mark (k)) return false; ctx->Flush (); return true; }
	bool wait (int k) override { return done.wait (k, main.p); }
};
class Handed final : public Change // video
{
public:
	Com<ID3D11DeviceContext> ctx; Com<ID3D11VideoDevice> vd; Com<ID3D11VideoContext> vc; Com<ID3D11VideoProcessorEnumerator> ve; Com<ID3D11VideoProcessor> vp; std::vector<Com<ID3D11VideoProcessorOutputView>> onto; std::map<ID3D11Texture2D*, Com<ID3D11VideoProcessorInputView>> from;
	bool start (ID3D11Device* d, int w, int h, int many, std::wstring& why)
	{
		d->AddRef (); dev.p = d; d->GetImmediateContext (ctx.put ()); D3D11_VIDEO_PROCESSOR_CONTENT_DESC c {}; c.InputFrameFormat = D3D11_VIDEO_FRAME_FORMAT_PROGRESSIVE; c.InputWidth = c.OutputWidth = (UINT)w; c.InputHeight = c.OutputHeight = (UINT)h; c.InputFrameRate = c.OutputFrameRate = {60, 1}; c.Usage = D3D11_VIDEO_USAGE_PLAYBACK_NORMAL; UINT can = 0;
		if (FAILED (dev.as (vd)) || FAILED (ctx.as (vc)) || FAILED (vd->CreateVideoProcessorEnumerator (&c, ve.put ())) || FAILED (ve->CheckVideoProcessorFormat (DXGI_FORMAT_NV12, &can)) || !(can & D3D11_VIDEO_PROCESSOR_FORMAT_SUPPORT_OUTPUT) || FAILED (vd->CreateVideoProcessor (ve.p, 0, vp.put ()))) { why = L"the card can't change its pictures"; return false; }
		D3D11_VIDEO_PROCESSOR_COLOR_SPACE rgb_ {}, yuv {}; yuv.YCbCr_Matrix = 1; yuv.Nominal_Range = D3D11_VIDEO_PROCESSOR_NOMINAL_RANGE_16_235; rgb_.Nominal_Range = D3D11_VIDEO_PROCESSOR_NOMINAL_RANGE_0_255; vc->VideoProcessorSetStreamColorSpace (vp.p, 0, &rgb_); vc->VideoProcessorSetOutputColorSpace (vp.p, &yuv); vc->VideoProcessorSetStreamAutoProcessingMode (vp.p, 0, FALSE);
		for (int i = 0; i < many; i++) { auto t = room (d, w, h, DXGI_FORMAT_NV12, D3D11_BIND_RENDER_TARGET); Com<ID3D11VideoProcessorOutputView> v; D3D11_VIDEO_PROCESSOR_OUTPUT_VIEW_DESC o {}; o.ViewDimension = D3D11_VPOV_DIMENSION_TEXTURE2D; if (!t || FAILED (vd->CreateVideoProcessorOutputView (t.p, ve.p, &o, v.put ()))) { why = L"its pictures can't be drawn on"; return false; } to.push_back (std::move (t)); onto.push_back (std::move (v)); } return true;
	}
	bool go (ID3D11Texture2D* p, int k) override
	{
		if (from.size () > 16) from.clear (); auto& v = from[p]; if (!v) { D3D11_VIDEO_PROCESSOR_INPUT_VIEW_DESC d {}; d.ViewDimension = D3D11_VPIV_DIMENSION_TEXTURE2D; if (FAILED (vd->CreateVideoProcessorInputView (p, ve.p, &d, v.put ()))) return false; } D3D11_VIDEO_PROCESSOR_STREAM q {}; q.Enable = TRUE; q.pInputSurface = v.p; if (FAILED (vc->VideoProcessorBlt (vp.p, onto[(size_t)k].p, 0, 1, &q))) return false; ctx->Flush (); return true;
	}
};
std::unique_ptr<Change> Change::make (const std::string& way, ID3D11Device* d, int w, int h, int many, std::wstring& why)
{
	if (way == "shader") { auto c = std::make_unique<Drawn> (); if (c->start (d, w, h, many, why)) return c; } else if (way == "video") { auto c = std::make_unique<Handed> (); if (c->start (d, w, h, many, why)) return c; } else why = L"no such way"; return nullptr;
}
} // namespace nabbed
