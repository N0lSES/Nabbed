#include "change.h"
#include <d3d10.h>
#include <d3d11_4.h>
#include <d3d12.h>
#include <d3dcompiler.h>
#include <dxgi1_2.h>
#include <map>

namespace nabbed
{
// BT.709, 16 to 235. A colour is for four points, and belongs beside the left two: two looks, each between two columns, make 1 2 1
static const char* const SHADERS = R"(
Texture2D<float4> t : register (t0); SamplerState s : register (s0);
#ifdef COMPUTE
RWTexture2D<unorm float> Y : register (u0); RWTexture2D<unorm float2> C : register (u1);
#endif
float light (float3 c) { return dot (c, float3 (0.182586, 0.614231, 0.062007)) + 0.062745; }
float2 tint (float3 c) { return float2 (dot (c, float3 (-0.100644, -0.338572, 0.439216)), dot (c, float3 (0.439216, -0.398942, -0.040274))) + 0.501961; }
float3 four (uint2 p) { uint w, h; t.GetDimensions (w, h); float2 z = float2 (w, h), a = float2 (p) * 2 + float2 (0, 1); return (t.SampleLevel (s, a / z, 0).rgb + t.SampleLevel (s, (a + float2 (1, 0)) / z, 0).rgb) / 2; }
#ifdef COMPUTE
[numthreads (8, 8, 1)] void y (uint3 i : SV_DispatchThreadID) { Y[i.xy] = light (t.Load (int3 (i.xy, 0)).rgb); }
[numthreads (8, 8, 1)] void c (uint3 i : SV_DispatchThreadID) { C[i.xy] = tint (four (i.xy)); }
#else
float4 v (uint i : SV_VertexID) : SV_Position { return float4 (float (i & 1) * 4 - 1, 1 - float (i >> 1) * 4, 0, 1); }
float y (float4 p : SV_Position) : SV_Target { return light (t.Load (int3 (p.xy, 0)).rgb); }
float2 c (float4 p : SV_Position) : SV_Target { return tint (four (uint2 (p.xy))); }
#endif
)";
static Com<ID3DBlob> compiled (const char* what, const char* as, bool compute)
{
	static const auto f = (pD3DCompile)(void*)GetProcAddress (LoadLibraryExW (L"d3dcompiler_47.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32), "D3DCompile"); Com<ID3DBlob> b, e; const D3D_SHADER_MACRO m[] = {{"COMPUTE", "1"}, {nullptr, nullptr}}; if (f) f (SHADERS, strlen (SHADERS), nullptr, compute ? m : nullptr, nullptr, what, as, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, b.put (), e.put ()); return b;
}
static Com<ID3D11Texture2D> room (ID3D11Device* d, int w, int h, DXGI_FORMAT f, UINT bind, UINT misc = 0)
{
	Com<ID3D11Texture2D> t; D3D11_TEXTURE2D_DESC q {}; q.Width = (UINT)w; q.Height = (UINT)h; q.MipLevels = q.ArraySize = 1; q.Format = f; q.SampleDesc.Count = 1; q.BindFlags = bind; q.MiscFlags = misc; if (SUCCEEDED (d->CreateTexture2D (&q, nullptr, t.put ()))) t->SetEvictionPriority (DXGI_RESOURCE_PRIORITY_MAXIMUM); return t; // (a game that fills the card's memory doesn't get this out of it)
}
static Com<IDXGIAdapter> adapterOf (ID3D11Device* d) { Com<IDXGIDevice> g; Com<IDXGIAdapter> a; if (SUCCEEDED (d->QueryInterface (__uuidof (IDXGIDevice), g.out ()))) g->GetAdapter (a.put ()); return a; }
static Com<ID3D11Device> another (ID3D11Device* like) // on the same card
{
	Com<ID3D11Device> d; const auto a = adapterOf (like); if (a) D3D11CreateDevice (a.p, D3D_DRIVER_TYPE_UNKNOWN, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION, d.put (), nullptr, nullptr); Com<IDXGIDevice> g; Com<ID3D10Multithread> m; if (d && SUCCEEDED (d.as (g))) g->SetGPUThreadPriority (7); if (d && SUCCEEDED (d.as (m))) m->SetMultithreadProtected (TRUE); return d;
}
struct Held3d { ID3D10Multithread* m; explicit Held3d (ID3D10Multithread* a) : m (a) { if (m) m->Enter (); } ~Held3d () { if (m) m->Leave (); } }; // several calls that belong together
struct Done // tells when the card has got as far as this
{
	Com<ID3D11Fence> f; Com<ID3D11DeviceContext4> c; std::vector<HANDLE> ev; UINT64 n = 0;
	bool start (ID3D11Device* d, ID3D11DeviceContext* x, int many) { Com<ID3D11Device5> q; if (FAILED (d->QueryInterface (__uuidof (ID3D11Device5), q.out ())) || FAILED (x->QueryInterface (__uuidof (ID3D11DeviceContext4), c.out ())) || FAILED (q->CreateFence (0, D3D11_FENCE_FLAG_NONE, __uuidof (ID3D11Fence), f.out ()))) return false; for (int i = 0; i < many; i++) ev.push_back (CreateEventW (nullptr, FALSE, FALSE, nullptr)); return true; }
	bool mark (int k) { n++; ResetEvent (ev[(size_t)k]); return SUCCEEDED (c->Signal (f.p, n)) && SUCCEEDED (f->SetEventOnCompletion (n, ev[(size_t)k])); }
	bool wait (int k) const { return WaitForSingleObject (ev[(size_t)k], 3000) == WAIT_OBJECT_0; }
	~Done () { for (const HANDLE h : ev) CloseHandle (h); }
};

class Drawn : public Change // shader, and what apart draws with
{
public:
	Com<ID3D11Device> main; Com<ID3D11DeviceContext> ctx; Com<ID3D10Multithread> held; Com<ID3D11VertexShader> v; Com<ID3D11PixelShader> y, c; Com<ID3D11SamplerState> s; std::vector<Com<ID3D11RenderTargetView>> ys, cs; std::map<ID3D11Texture2D*, Com<ID3D11ShaderResourceView>> from; int w = 0, h = 0; Done done;
	bool shaders (ID3D11Device* d, int a, int b)
	{
		w = a; h = b; d->AddRef (); main.p = d; d->GetImmediateContext (ctx.put ()); main.as (held); const auto p = compiled ("v", "vs_5_0", false), q = compiled ("y", "ps_5_0", false), r = compiled ("c", "ps_5_0", false); D3D11_SAMPLER_DESC z {}; z.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR; z.AddressU = z.AddressV = z.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP; z.MaxLOD = D3D11_FLOAT32_MAX;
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
	bool wait (int k) override { return done.wait (k); }
};
class Apart final : public Drawn // OBS's way (gpu_encode in libobs/obs-video-gpu-encode.c, and nvenc-d3d11.c)
{
public:
	std::vector<Com<ID3D11Texture2D>> mine, its; std::vector<Com<IDXGIKeyedMutex>> a, b; Com<ID3D11DeviceContext> other;
	bool begin (ID3D11Device* d, int x, int z, int many, std::wstring& why)
	{
		if (!shaders (d, x, z)) { why = L"its shaders"; return false; } dev = another (d); if (!dev) { why = L"a device of its own"; return false; } dev->GetImmediateContext (other.put ());
		for (int i = 0; i < many; i++)
		{
			auto t = room (d, w, h, DXGI_FORMAT_NV12, D3D11_BIND_RENDER_TARGET, D3D11_RESOURCE_MISC_SHARED_KEYEDMUTEX), o = room (dev.p, w, h, DXGI_FORMAT_NV12, D3D11_BIND_RENDER_TARGET); Com<IDXGIResource> r; HANDLE s = nullptr; Com<ID3D11Texture2D> q; Com<IDXGIKeyedMutex> k, l; if (!t || !o || !onto (t.p) || FAILED (t.as (r)) || FAILED (r->GetSharedHandle (&s)) || FAILED (dev->OpenSharedResource (s, __uuidof (ID3D11Texture2D), q.out ())) || FAILED (t.as (k)) || FAILED (q.as (l))) { why = L"sharing its pictures"; return false; }
			mine.push_back (std::move (t)); its.push_back (std::move (q)); a.push_back (std::move (k)); b.push_back (std::move (l)); to.push_back (std::move (o));
		}
		return true;
	}
	bool go (ID3D11Texture2D* p, int k) override { const Held3d l (held.p); if (a[(size_t)k]->AcquireSync (0, 500) != S_OK) return false; const bool ok = draw (p, k); a[(size_t)k]->ReleaseSync (1); ctx->Flush (); return ok; }
	bool wait (int k) override { if (b[(size_t)k]->AcquireSync (1, 3000) != S_OK) return false; other->CopyResource (to[(size_t)k].p, its[(size_t)k].p); b[(size_t)k]->ReleaseSync (0); return true; }
};
class Copied3d final : public Change // copy
{
public:
	Com<ID3D11DeviceContext> ctx; Com<ID3D10Multithread> held; Done done;
	bool start (ID3D11Device* d, int w, int h, int many, std::wstring& why) { rgb = true; d->AddRef (); dev.p = d; d->GetImmediateContext (ctx.put ()); dev.as (held); if (!done.start (d, ctx.p, many)) { why = L"this Windows is too old for it"; return false; } for (int i = 0; i < many; i++) { auto t = room (d, w, h, DXGI_FORMAT_B8G8R8A8_UNORM, D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE); if (!t) { why = L"room for its pictures"; return false; } to.push_back (std::move (t)); } return true; }
	bool go (ID3D11Texture2D* p, int k) override { const Held3d l (held.p); ctx->CopyResource (to[(size_t)k].p, p); if (!done.mark (k)) return false; ctx->Flush (); return true; }
	bool wait (int k) override { return done.wait (k); }
};
class Worked final : public Change // compute. Games draw on one queue, and this has another that runs beside it
{
public:
	Com<ID3D11DeviceContext> ctx; Com<ID3D10Multithread> held; Com<ID3D11DeviceContext4> c4; Com<ID3D11Fence> f11; Com<ID3D12Device> d12; Com<ID3D12CommandQueue> queue; Com<ID3D12Fence> f12, ready; Com<ID3D12RootSignature> root; Com<ID3D12PipelineState> py, pc; Com<ID3D12DescriptorHeap> heap; UINT64 n = 0;
	struct Each { Com<ID3D11Texture2D> in; Com<ID3D12Resource> a, b; Com<ID3D12CommandAllocator> all; Com<ID3D12GraphicsCommandList> list; HANDLE done = nullptr; }; std::vector<Each> each;
	~Worked () { if (queue && ready && n) { const HANDLE e = CreateEventW (nullptr, FALSE, FALSE, nullptr); if (ready->GetCompletedValue () < n && SUCCEEDED (ready->SetEventOnCompletion (n, e))) WaitForSingleObject (e, 3000); CloseHandle (e); } for (auto& e : each) if (e.done) CloseHandle (e.done); }
	template <class T> static bool share (ID3D11Texture2D* t, ID3D12Device* d, T& o) { Com<IDXGIResource1> r; HANDLE h = nullptr; if (FAILED (t->QueryInterface (__uuidof (IDXGIResource1), r.out ())) || FAILED (r->CreateSharedHandle (nullptr, GENERIC_ALL, nullptr, &h))) return false; const HRESULT hr = d->OpenSharedHandle (h, __uuidof (ID3D12Resource), o.out ()); CloseHandle (h); return SUCCEEDED (hr); }
	bool start (ID3D11Device* d, int w, int h, int many, std::wstring& why)
	{
		const auto no = [&] (const wchar_t* t) { why = t; return false; }; const HMODULE dll = LoadLibraryExW (L"d3d12.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32); const auto make = dll ? (PFN_D3D12_CREATE_DEVICE)(void*)GetProcAddress (dll, "D3D12CreateDevice") : nullptr; using Serial = HRESULT (WINAPI*) (const D3D12_ROOT_SIGNATURE_DESC*, D3D_ROOT_SIGNATURE_VERSION, ID3DBlob**, ID3DBlob**); const auto pack = dll ? (Serial)(void*)GetProcAddress (dll, "D3D12SerializeRootSignature") : nullptr;
		if (!make || !pack || FAILED (make (adapterOf (d).p, D3D_FEATURE_LEVEL_11_0, __uuidof (ID3D12Device), d12.out ()))) return no (L"no DirectX 12"); d->GetImmediateContext (ctx.put ()); d->QueryInterface (__uuidof (ID3D10Multithread), held.out ()); dev = another (d); if (!dev) return no (L"a device of its own");
		D3D12_COMMAND_QUEUE_DESC q {}; q.Type = D3D12_COMMAND_LIST_TYPE_COMPUTE; q.Priority = D3D12_COMMAND_QUEUE_PRIORITY_GLOBAL_REALTIME; if (FAILED (d12->CreateCommandQueue (&q, __uuidof (ID3D12CommandQueue), queue.out ()))) { q.Priority = D3D12_COMMAND_QUEUE_PRIORITY_HIGH; if (FAILED (d12->CreateCommandQueue (&q, __uuidof (ID3D12CommandQueue), queue.out ()))) return no (L"a queue"); } // (the first is for administrators)
		Com<ID3D11Device5> d5; HANDLE s = nullptr; if (FAILED (d->QueryInterface (__uuidof (ID3D11Device5), d5.out ())) || FAILED (ctx.as (c4)) || FAILED (d5->CreateFence (0, D3D11_FENCE_FLAG_SHARED, __uuidof (ID3D11Fence), f11.out ())) || FAILED (f11->CreateSharedHandle (nullptr, GENERIC_ALL, nullptr, &s))) return no (L"a fence"); const HRESULT hr = d12->OpenSharedHandle (s, __uuidof (ID3D12Fence), f12.out ()); CloseHandle (s); if (FAILED (hr) || FAILED (d12->CreateFence (0, D3D12_FENCE_FLAG_NONE, __uuidof (ID3D12Fence), ready.out ()))) return no (L"sharing a fence");
		D3D12_DESCRIPTOR_RANGE r[2] {}; r[0].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV; r[0].NumDescriptors = 1; r[1].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_UAV; r[1].NumDescriptors = 2; r[1].OffsetInDescriptorsFromTableStart = 1; D3D12_ROOT_PARAMETER p {}; p.ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE; p.DescriptorTable = {2, r}; D3D12_STATIC_SAMPLER_DESC z {}; z.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR; z.AddressU = z.AddressV = z.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP; z.MaxLOD = D3D12_FLOAT32_MAX; z.ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER;
		D3D12_ROOT_SIGNATURE_DESC g {}; g.NumParameters = 1; g.pParameters = &p; g.NumStaticSamplers = 1; g.pStaticSamplers = &z; Com<ID3DBlob> b, e; if (FAILED (pack (&g, D3D_ROOT_SIGNATURE_VERSION_1, b.put (), e.put ())) || FAILED (d12->CreateRootSignature (0, b->GetBufferPointer (), b->GetBufferSize (), __uuidof (ID3D12RootSignature), root.out ()))) return no (L"its layout");
		for (const bool light : {true, false}) { const auto code = compiled (light ? "y" : "c", "cs_5_0", true); D3D12_COMPUTE_PIPELINE_STATE_DESC c {}; c.pRootSignature = root.p; if (!code) return no (L"its shaders"); c.CS = {code->GetBufferPointer (), code->GetBufferSize ()}; if (FAILED (d12->CreateComputePipelineState (&c, __uuidof (ID3D12PipelineState), (light ? py : pc).out ()))) return no (L"its program"); }
		D3D12_DESCRIPTOR_HEAP_DESC v {}; v.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV; v.NumDescriptors = (UINT)many * 3; v.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE; if (FAILED (d12->CreateDescriptorHeap (&v, __uuidof (ID3D12DescriptorHeap), heap.out ()))) return no (L"room for its views"); const UINT step = d12->GetDescriptorHandleIncrementSize (v.Type);
#ifdef __MINGW32__
		D3D12_CPU_DESCRIPTOR_HANDLE cpu; D3D12_GPU_DESCRIPTOR_HANDLE gpu; heap->GetCPUDescriptorHandleForHeapStart (&cpu); heap->GetGPUDescriptorHandleForHeapStart (&gpu);
#else
		D3D12_CPU_DESCRIPTOR_HANDLE cpu = heap->GetCPUDescriptorHandleForHeapStart (); D3D12_GPU_DESCRIPTOR_HANDLE gpu = heap->GetGPUDescriptorHandleForHeapStart ();
#endif
		const UINT shared = D3D11_RESOURCE_MISC_SHARED | D3D11_RESOURCE_MISC_SHARED_NTHANDLE;
		for (int i = 0; i < many; i++)
		{
			each.emplace_back (); Each& x = each.back (); x.in = room (d, w, h, DXGI_FORMAT_B8G8R8A8_UNORM, D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET, shared); auto t = room (dev.p, w, h, DXGI_FORMAT_NV12, D3D11_BIND_UNORDERED_ACCESS | D3D11_BIND_RENDER_TARGET, shared); if (!t) t = room (dev.p, w, h, DXGI_FORMAT_NV12, D3D11_BIND_UNORDERED_ACCESS, shared); if (!x.in || !t) return no (L"room for its pictures"); if (!share (x.in.p, d12.p, x.a) || !share (t.p, d12.p, x.b)) return no (L"sharing its pictures"); to.push_back (std::move (t)); x.done = CreateEventW (nullptr, FALSE, FALSE, nullptr);
			D3D12_UNORDERED_ACCESS_VIEW_DESC o {}; o.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2D; const D3D12_GPU_DESCRIPTOR_HANDLE at = gpu; d12->CreateShaderResourceView (x.a.p, nullptr, cpu); cpu.ptr += step; o.Format = DXGI_FORMAT_R8_UNORM; d12->CreateUnorderedAccessView (x.b.p, nullptr, &o, cpu); cpu.ptr += step; o.Format = DXGI_FORMAT_R8G8_UNORM; o.Texture2D.PlaneSlice = 1; d12->CreateUnorderedAccessView (x.b.p, nullptr, &o, cpu); cpu.ptr += step; gpu.ptr += (UINT64)step * 3;
			if (FAILED (d12->CreateCommandAllocator (q.Type, __uuidof (ID3D12CommandAllocator), x.all.out ())) || FAILED (d12->CreateCommandList (0, q.Type, x.all.p, py.p, __uuidof (ID3D12GraphicsCommandList), x.list.out ()))) return no (L"its list"); auto* l = x.list.p; // (written once, and run for every picture)
			const auto turn = [&] (bool back) { D3D12_RESOURCE_BARRIER u[2] {}; for (int k = 0; k < 2; k++) { u[k].Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION; u[k].Transition.pResource = k ? x.b.p : x.a.p; u[k].Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES; u[k].Transition.StateBefore = D3D12_RESOURCE_STATE_COMMON; u[k].Transition.StateAfter = k ? D3D12_RESOURCE_STATE_UNORDERED_ACCESS : D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE; if (back) std::swap (u[k].Transition.StateBefore, u[k].Transition.StateAfter); } l->ResourceBarrier (2, u); };
			l->SetDescriptorHeaps (1, &heap.p); l->SetComputeRootSignature (root.p); l->SetComputeRootDescriptorTable (0, at); turn (false); l->Dispatch ((UINT)(w + 7) / 8, (UINT)(h + 7) / 8, 1); l->SetPipelineState (pc.p); l->Dispatch ((UINT)(w / 2 + 7) / 8, (UINT)(h / 2 + 7) / 8, 1); turn (true); if (FAILED (l->Close ())) return no (L"closing its list");
		}
		return true;
	}
	bool go (ID3D11Texture2D* p, int k) override
	{
		Each& x = each[(size_t)k]; n++; { const Held3d l (held.p); ctx->CopyResource (x.in.p, p); if (FAILED (c4->Signal (f11.p, n))) return false; ctx->Flush (); }
		ID3D12CommandList* const l = x.list.p; if (FAILED (queue->Wait (f12.p, n))) return false; queue->ExecuteCommandLists (1, &l); ResetEvent (x.done); return SUCCEEDED (queue->Signal (ready.p, n)) && SUCCEEDED (ready->SetEventOnCompletion (n, x.done)) && SUCCEEDED (d12->GetDeviceRemovedReason ());
	}
	bool wait (int k) override { return WaitForSingleObject (each[(size_t)k].done, 3000) == WAIT_OBJECT_0; }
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
	if (way == "shader") { auto c = std::make_unique<Drawn> (); if (c->start (d, w, h, many, why)) return c; } else if (way == "apart") { auto c = std::make_unique<Apart> (); if (c->begin (d, w, h, many, why)) return c; } else if (way == "copy") { auto c = std::make_unique<Copied3d> (); if (c->start (d, w, h, many, why)) return c; } else if (way == "compute") { auto c = std::make_unique<Worked> (); if (c->start (d, w, h, many, why)) return c; } else if (way == "video") { auto c = std::make_unique<Handed> (); if (c->start (d, w, h, many, why)) return c; } else why = L"no such way"; return nullptr;
}
} // namespace nabbed
