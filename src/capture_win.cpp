// Asking Windows what a window or a screen looks like. The way of doing it follows OBS's libobs-winrt/winrt-capture.cpp
// (GPL-2.0-or-later, https://github.com/obsproject/obs-studio): get_client_box is theirs.
#include "capture.h"
#ifndef NO_WEB
#include <dwmapi.h>
#include <inspectable.h>
#include <unknwn.h>
#include <windows.graphics.capture.interop.h>
#include <windows.graphics.directx.direct3d11.interop.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Foundation.Metadata.h>
#include <winrt/Windows.Graphics.Capture.h>
#include <winrt/Windows.Graphics.DirectX.h>
#include <winrt/Windows.Graphics.DirectX.Direct3D11.h>
#include <winrt/Windows.Media.Control.h>

namespace nabbed
{
double since (int64_t);
namespace cap = winrt::Windows::Graphics::Capture;
using winrt::Windows::Foundation::Metadata::ApiInformation;
static constexpr auto BGRA = winrt::Windows::Graphics::DirectX::DirectXPixelFormat::B8G8R8A8UIntNormalized;
static bool has (const wchar_t* what) { return ApiInformation::IsPropertyPresent (L"Windows.Graphics.Capture.GraphicsCaptureSession", what); }
static bool clientBox (HWND window, uint32_t width, uint32_t height, D3D11_BOX& b) // only what's inside its frame
{
	RECT client {}, all {}; POINT at {};
	if (IsIconic (window) || !GetClientRect (window, &client) || client.right <= 0 || client.bottom <= 0 || DwmGetWindowAttribute (window, DWMWA_EXTENDED_FRAME_BOUNDS, &all, sizeof all) != S_OK || !ClientToScreen (window, &at)) return false;
	b.left = at.x > all.left ? (UINT)(at.x - all.left) : 0; b.top = at.y > all.top ? (UINT)(at.y - all.top) : 0; const uint32_t w = width > b.left ? std::min (width - b.left, (uint32_t)client.right) : 1, h = height > b.top ? std::min (height - b.top, (uint32_t)client.bottom) : 1;
	b.right = b.left + w; b.bottom = b.top + h; b.front = 0; b.back = 1; return b.right <= width && b.bottom <= height;
}
// What Windows sends is kept the moment it arrives, and only the newest. There's only room for a few: left until the next
// picture's due, a game that's faster than that fills it up, Windows has to stop, and what's found then is old already.
struct Arrived
{
	std::mutex lock; cap::Direct3D11CaptureFramePool pool {nullptr}; cap::Direct3D11CaptureFrame newest {nullptr}; std::atomic<int64_t>* came = nullptr; bool shut = false;
	void fetch () // (locked)
	{
		if (shut || !pool) return; while (const auto f = pool.TryGetNextFrame ()) { if (newest) newest.Close (); newest = f; if (came) (*came)++; }
	}
};
class Asked final : public Grab
{
public:
	Asked (ID3D11Device* d, HWND a, HMONITOR m, bool pointer) : win (a)
	{
		dev.copy_from (d); d->GetImmediateContext (ctx.put ()); const auto g = dev.as<IDXGIDevice> (); winrt::com_ptr<::IInspectable> i; winrt::check_hresult (CreateDirect3D11DeviceFromDXGIDevice (g.get (), i.put ())); device = i.as<winrt::Windows::Graphics::DirectX::Direct3D11::IDirect3DDevice> ();
		const auto make = winrt::get_activation_factory<cap::GraphicsCaptureItem, IGraphicsCaptureItemInterop> (); winrt::check_hresult (a ? make->CreateForWindow (a, winrt::guid_of<ABI::Windows::Graphics::Capture::IGraphicsCaptureItem> (), winrt::put_abi (item)) : make->CreateForMonitor (m, winrt::guid_of<ABI::Windows::Graphics::Capture::IGraphicsCaptureItem> (), winrt::put_abi (item)));
		size = item.Size (); pool = cap::Direct3D11CaptureFramePool::CreateFreeThreaded (device, BGRA, ROOM, size); in->pool = pool; in->came = &came; arrived = pool.FrameArrived (winrt::auto_revoke, [in = in] (auto&&, auto&&) { std::lock_guard l (in->lock); try { in->fetch (); } catch (const winrt::hresult_error&) { /* it's being closed */ } }); session = pool.CreateCaptureSession (item); closed = item.Closed (winrt::auto_revoke, [this] (auto&&, auto&&) { shut = true; });
		if (has (L"IsBorderRequired")) try { cap::GraphicsCaptureAccess::RequestAccessAsync (cap::GraphicsCaptureAccessKind::Borderless).get (); session.IsBorderRequired (false); } catch (const winrt::hresult_error&) { /* there's a yellow edge around it, then. It isn't in the picture */ }
		if (has (L"IsCursorCaptureEnabled")) session.IsCursorCaptureEnabled (pointer);
		if (has (L"MinUpdateInterval")) [] (auto s) { if constexpr (requires { s.MinUpdateInterval (winrt::Windows::Foundation::TimeSpan {}); }) s.MinUpdateInterval (winrt::Windows::Foundation::TimeSpan {every.load ()}); } (session); // (Windows 11 stops at 60 a second otherwise, and every one is work for the card. Twice as many as are used, as OBS asks for)
		session.StartCapture ();
	}
	~Asked () { try { { std::lock_guard l (in->lock); in->shut = true; in->came = nullptr; if (in->newest) in->newest.Close (); in->newest = nullptr; in->pool = nullptr; } arrived.revoke (); closed.revoke (); session.Close (); pool.Close (); } catch (...) { /* it's gone already */ } }
	bool look () override
	{
		if (shut) { over = true; return false; }
		try
		{
			cap::Direct3D11CaptureFrame last {nullptr}; { std::lock_guard l (in->lock); in->fetch (); last = std::exchange (in->newest, nullptr); } if (!last) return false; { LARGE_INTEGER f; QueryPerformanceFrequency (&f); const int64_t c = last.SystemRelativeTime ().count (); at = std::max (at, since (c / 10000000 * f.QuadPart + c % 10000000 * f.QuadPart / 10000000)); }
			const auto surface = last.Surface ().as<::Windows::Graphics::DirectX::Direct3D11::IDirect3DDxgiInterfaceAccess> (); winrt::com_ptr<ID3D11Texture2D> t; winrt::check_hresult (surface->GetInterface (winrt::guid_of<ID3D11Texture2D> (), t.put_void ())); D3D11_TEXTURE2D_DESC d; t->GetDesc (&d); const auto now = last.ContentSize (); D3D11_BOX b {0, 0, 0, std::min (d.Width, (UINT)std::max (1, now.Width)), std::min (d.Height, (UINT)std::max (1, now.Height)), 1}; bool ok = true; if (win) ok = clientBox (win, b.right, b.bottom, b);
			if (ok)
			{
				const int a = (int)(b.right - b.left), c = (int)(b.bottom - b.top); if (!tex || a != w || c != h) { D3D11_TEXTURE2D_DESC q {}; q.Width = (UINT)a; q.Height = (UINT)c; q.MipLevels = q.ArraySize = 1; q.Format = DXGI_FORMAT_B8G8R8A8_UNORM; q.SampleDesc.Count = 1; q.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET; winrt::check_hresult (dev->CreateTexture2D (&q, nullptr, tex.put ())); tex->SetEvictionPriority (DXGI_RESOURCE_PRIORITY_MAXIMUM); w = a; h = c; }
				ctx->CopySubresourceRegion (tex.p, 0, 0, 0, 0, t.get (), 0, &b);
			}
			last.Close (); if (now.Width != size.Width || now.Height != size.Height) { size = now; if (size.Width > 0 && size.Height > 0) { std::lock_guard l (in->lock); if (in->newest) in->newest.Close (); in->newest = nullptr; pool.Recreate (device, BGRA, ROOM, size); } } return ok;
		}
		catch (const winrt::hresult_error&) { over = true; return false; }
	}
private:
	static constexpr int ROOM = 3; const std::shared_ptr<Arrived> in = std::make_shared<Arrived> (); cap::Direct3D11CaptureFramePool::FrameArrived_revoker arrived;
	HWND win; winrt::com_ptr<ID3D11Device> dev; winrt::com_ptr<ID3D11DeviceContext> ctx; winrt::Windows::Graphics::DirectX::Direct3D11::IDirect3DDevice device {nullptr}; cap::GraphicsCaptureItem item {nullptr}; cap::Direct3D11CaptureFramePool pool {nullptr}; cap::GraphicsCaptureSession session {nullptr}; cap::GraphicsCaptureItem::Closed_revoker closed; winrt::Windows::Graphics::SizeInt32 size {}; std::atomic<bool> shut {false};
};
std::unique_ptr<Grab> winGrab (ID3D11Device* d, HWND a, HMONITOR m, bool pointer)
{
	try { static const bool can = ApiInformation::IsApiContractPresent (L"Windows.Foundation.UniversalApiContract", 8) && cap::GraphicsCaptureSession::IsSupported (); if (!can) return nullptr; return std::make_unique<Asked> (d, a, m, pointer); } catch (const winrt::hresult_error&) { return nullptr; }
}
Playing playing ()
{
	namespace mc = winrt::Windows::Media::Control; Playing p;
	try { const auto m = mc::GlobalSystemMediaTransportControlsSessionManager::RequestAsync ().get (); for (const auto& s : m.GetSessions ()) { const auto i = s.GetPlaybackInfo (); if (!i || i.PlaybackStatus () != mc::GlobalSystemMediaTransportControlsSessionPlaybackStatus::Playing) continue; const auto q = s.TryGetMediaPropertiesAsync ().get (); Playing a {std::wstring (q.Title ()), std::wstring (q.Artist ()), true}; if (a.title.empty ()) continue; std::wstring who (s.SourceAppUserModelId ()); for (auto& c : who) c = (wchar_t)towlower (c); if (who.find (L"nabbit") != std::wstring::npos) return a; if (!p.on) p = a; } } catch (const winrt::hresult_error&) { /* nothing's playing, then */ }
	return p;
}
} // namespace nabbed
#endif
