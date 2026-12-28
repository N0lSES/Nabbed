#include "preview.h"
#include "ui.h"
#include <d2d1_1.h>

namespace nabbed
{
struct Preview::Its
{
	Com<ID3D11Texture2D> left; Com<IDXGIKeyedMutex> a, b; Com<ID3D11Device> dev; Com<ID3D11DeviceContext> ctx; Com<ID2D1Factory1> d2d; Com<ID2D1DeviceContext> d2; Com<ID2D1Bitmap1> bmp; Com<ID3D11Texture2D> mine; Com<IDXGISwapChain1> chain; HWND at = nullptr; UINT cw = 0, ch = 0;
};
Preview::Preview (int a, int b) : w (a), h (b), its (std::make_unique<Its> ()) {}
std::unique_ptr<Preview> Preview::make (ID3D11Device* d, int w, int h)
{
	std::unique_ptr<Preview> p (new Preview (w, h)); auto& i = *p->its; Com<IDXGIDevice> g, g2; Com<IDXGIAdapter> ad; Com<IDXGIResource> r; HANDLE s = nullptr; Com<ID2D1Device> dd; Com<IDXGISurface> face; Com<ID3D11Texture2D> its;
	D3D11_TEXTURE2D_DESC q {}; q.Width = (UINT)w; q.Height = (UINT)h; q.MipLevels = q.ArraySize = 1; q.Format = DXGI_FORMAT_B8G8R8A8_UNORM; q.SampleDesc.Count = 1; q.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET; q.MiscFlags = D3D11_RESOURCE_MISC_SHARED_KEYEDMUTEX;
	if (FAILED (d->QueryInterface (__uuidof (IDXGIDevice), g.out ())) || FAILED (g->GetAdapter (ad.put ())) || FAILED (d->CreateTexture2D (&q, nullptr, i.left.put ())) || FAILED (i.left.as (i.a)) || FAILED (i.left.as (r)) || FAILED (r->GetSharedHandle (&s))) return nullptr;
	if (FAILED (D3D11CreateDevice (ad.p, D3D_DRIVER_TYPE_UNKNOWN, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION, i.dev.put (), nullptr, i.ctx.put ())) || FAILED (i.dev.as (g2)) || FAILED (i.dev->OpenSharedResource (s, __uuidof (ID3D11Texture2D), its.out ())) || FAILED (its.as (i.b))) return nullptr;
	g2->SetGPUThreadPriority (-4); // (after the recording, which has a device of its own)
	i.mine = its; D2D1_BITMAP_PROPERTIES1 b {}; b.pixelFormat = {DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE}; b.dpiX = b.dpiY = 96;
	if (FAILED (D2D1CreateFactory (D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof (ID2D1Factory1), nullptr, i.d2d.out ())) || FAILED (i.d2d->CreateDevice (g2.p, dd.put ())) || FAILED (dd->CreateDeviceContext (D2D1_DEVICE_CONTEXT_OPTIONS_NONE, i.d2.put ())) || FAILED (its.as (face)) || FAILED (i.d2->CreateBitmapFromDxgiSurface (face.p, &b, i.bmp.put ()))) return nullptr;
	p->thread = std::thread ([x = p.get ()] { x->run (); }); return p;
}
Preview::~Preview () { { std::lock_guard l (lock); quit = true; } wake.notify_all (); if (thread.joinable ()) thread.join (); }
bool Preview::offer (ID3D11DeviceContext* ctx, ID3D11Texture2D* t, HWND h, std::optional<Area> m)
{
	{ std::lock_guard l (lock); if (ready || !h) return false; } if (its->a->AcquireSync (0, 0) != S_OK) return false; ctx->CopyResource (its->left.p, t); its->a->ReleaseSync (1); ctx->Flush (); { std::lock_guard l (lock); ready = true; on = h; mark = m; } wake.notify_all (); return true;
}
void Preview::run ()
{
	for (;;)
	{
		HWND h; std::optional<Area> m; { std::unique_lock l (lock); wake.wait (l, [this] { return quit || ready; }); if (quit) return; h = on; m = mark; } HRESULT hr; while ((hr = its->b->AcquireSync (1, 100)) == (HRESULT)WAIT_TIMEOUT) { std::lock_guard l (lock); if (quit) return; } if (FAILED (hr)) return; if (IsWindow (h)) draw (h, m); its->b->ReleaseSync (0); std::lock_guard l (lock); ready = false;
	}
}
void Preview::draw (HWND v, std::optional<Area> m)
{
	auto& i = *its; RECT r {}; GetClientRect (v, &r); const UINT a = (UINT)std::max (8L, r.right), b = (UINT)std::max (8L, r.bottom); if (i.chain && i.at != v) i.chain = {};
	if (!i.chain)
	{
		Com<IDXGIDevice> g; Com<IDXGIAdapter> ad; Com<IDXGIFactory2> f; if (FAILED (i.dev.as (g)) || FAILED (g->GetAdapter (ad.put ())) || FAILED (ad->GetParent (__uuidof (IDXGIFactory2), f.out ()))) return; DXGI_SWAP_CHAIN_DESC1 d {}; d.Width = a; d.Height = b; d.Format = DXGI_FORMAT_B8G8R8A8_UNORM; d.SampleDesc.Count = 1; d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; d.BufferCount = 2; d.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD; d.Scaling = DXGI_SCALING_STRETCH; d.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
		if (FAILED (f->CreateSwapChainForHwnd (i.dev.p, v, &d, nullptr, nullptr, i.chain.put ()))) { d.BufferCount = 1; d.SwapEffect = DXGI_SWAP_EFFECT_DISCARD; if (FAILED (f->CreateSwapChainForHwnd (i.dev.p, v, &d, nullptr, nullptr, i.chain.put ()))) return; } f->MakeWindowAssociation (v, DXGI_MWA_NO_ALT_ENTER); i.at = v; i.cw = a; i.ch = b;
	}
	else if (a != i.cw || b != i.ch) { if (FAILED (i.chain->ResizeBuffers (0, a, b, DXGI_FORMAT_UNKNOWN, 0))) { i.chain = {}; return; } i.cw = a; i.ch = b; }
	{
		Com<IDXGISurface> s; Com<ID2D1Bitmap1> k; if (FAILED (i.chain->GetBuffer (0, __uuidof (IDXGISurface), s.out ()))) return; D2D1_BITMAP_PROPERTIES1 p {}; p.pixelFormat = {DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE}; p.dpiX = p.dpiY = 96; p.bitmapOptions = D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW; auto* d = i.d2.p; if (FAILED (d->CreateBitmapFromDxgiSurface (s.p, &p, k.put ()))) return;
		d->SetTarget (k.p); d->BeginDraw (); const D2D1_RECT_F all {0, 0, (float)a, (float)b}; d->DrawBitmap (i.bmp.p, &all, 1, D2D1_INTERPOLATION_MODE_MULTI_SAMPLE_LINEAR, nullptr, nullptr);
		if (m)
		{
			const Canvas c (d); const float z = (float)GetDpiForWindow (v) / 96; const Area& q = *m; const D2D1_RECT_F e {(float)(q.x * a), (float)(q.y * b), (float)((q.x + q.w) * a), (float)((q.y + q.h) * b)}; c.frame (e, colour::text, std::max (1.f, 2 * z)); const float n = 5 * z; for (const float x : {e.left, e.right}) for (const float y : {e.top, e.bottom}) { const float px = std::clamp (x, n, (float)a - n), py = std::clamp (y, n, (float)b - n); const D2D1_RECT_F f {px - n, py - n, px + n, py + n}; c.fill (f, colour::white); c.frame (f, colour::ink, std::max (1.f, z)); }
		}
		d->EndDraw (); d->SetTarget (nullptr);
	}
	i.chain->Present (0, 0); shown++;
}
} // namespace nabbed
