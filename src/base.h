// What everything shares: text, COM pointers, boxes and pictures.
#pragma once
#include <windows.h>
#include <objbase.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace nabbed
{
namespace fs = std::filesystem;
inline std::wstring wide (const std::string& s)
{
	std::wstring w ((size_t)MultiByteToWideChar (CP_UTF8, 0, s.data (), (int)s.size (), nullptr, 0), 0);
	MultiByteToWideChar (CP_UTF8, 0, s.data (), (int)s.size (), w.data (), (int)w.size ());
	return w;
}
inline std::string utf8 (const std::wstring& w)
{
	std::string s ((size_t)WideCharToMultiByte (CP_UTF8, 0, w.data (), (int)w.size (), nullptr, 0, nullptr, nullptr), 0);
	WideCharToMultiByte (CP_UTF8, 0, w.data (), (int)w.size (), s.data (), (int)s.size (), nullptr, nullptr);
	return s;
}
template <class T> struct Com
{
	T* p = nullptr;
	Com () = default;
	Com (const Com& o) : p (o.p) { if (p) p->AddRef (); }
	Com (Com&& o) noexcept : p (o.p) { o.p = nullptr; }
	Com& operator= (Com o) noexcept { std::swap (p, o.p); return *this; }
	~Com () { if (p) p->Release (); }
	T* operator-> () const { return p; }
	explicit operator bool () const { return p != nullptr; }
	T** put () { if (p) { p->Release (); p = nullptr; } return &p; }
	void** out () { return (void**)put (); }
	template <class U> HRESULT as (Com<U>& o) const { return p ? p->QueryInterface (__uuidof (U), o.out ()) : E_POINTER; }
};
struct Pt { float x = 0, y = 0; };
struct Box
{
	int x = 0, y = 0, w = 0, h = 0;
	int right () const { return x + w; }
	int bottom () const { return y + h; }
	bool has (int a, int b) const { return a >= x && b >= y && a < x + w && b < y + h; }
	bool operator== (const Box&) const = default;
	Box cut (const Box& o) const { const int l = std::max (x, o.x), t = std::max (y, o.y); return {l, t, std::max (0, std::min (right (), o.right ()) - l), std::max (0, std::min (bottom (), o.bottom ()) - t)}; }
	static Box of (const RECT& r) { return {r.left, r.top, r.right - r.left, r.bottom - r.top}; }
	static Box between (int a, int b, int c, int d) { return {std::min (a, c), std::min (b, d), std::abs (c - a), std::abs (d - b)}; }
};
// A picture in memory: BGRA, every pixel solid.
struct Image
{
	int w = 0, h = 0;
	std::vector<uint32_t> px;
	Image () = default;
	Image (int a, int b, uint32_t c = 0xFF000000) : w (a), h (b), px ((size_t)a * b, c) {}
	uint32_t at (int x, int y) const { return px[(size_t)y * w + x]; }
	uint32_t& at (int x, int y) { return px[(size_t)y * w + x]; }
	explicit operator bool () const { return w > 0 && h > 0; }
};
using Picture = std::shared_ptr<const Image>;
void hurry (const wchar_t* as); // this thread can't wait: Windows gives it its turn even when a game wants everything. as: "Capture" or "Audio"
} // namespace nabbed
