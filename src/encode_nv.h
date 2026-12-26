// NVIDIA's own encoder, asked directly and not by way of Windows. How it's kept busy without anything waiting for it
// follows OBS's plugins/obs-nvenc (GPL-2.0-or-later, https://github.com/obsproject/obs-studio).
//   Windows' way of using it does one picture at a time, each only started when the one before is out. Beside a game that
//   has all of the card, that's too few. Here several are under way at once: one thread hands them over, another waits for
//   them, and drawing the next picture waits for neither.
#pragma once
#include "base.h"
#include <d3d11.h>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <utility>
#include <thread>

namespace nabbed
{
class Nv
{
public:
	static std::unique_ptr<Nv> make (ID3D11Device*, int w, int h, int fps, int bits, std::wstring& why); // null: there isn't one, or its driver is too old. why: which
	~Nv ();
	ID3D11Texture2D* room (); // an NV12 picture to draw on. Null when they're all under way
	void give (int64_t n, bool key); // the one from room, drawn. n: which picture it is
	struct Out { std::vector<uint8_t> data; int64_t n = 0; }; // H.264, as it comes
	std::vector<Out> take ();
	int underway () const { std::lock_guard l (lock); return (int)(given - got); }
	bool broken (std::wstring* what = nullptr) const { if (!bad) return false; std::lock_guard l (lock); if (what) *what = why; return true; }
	std::vector<ID3D11Texture2D*> pictures () const;
	static constexpr int64_t MANY = 12;
	static void* start; // (the test's own, in place of the driver's)
private:
	Nv () = default; struct Its; struct Slot; std::unique_ptr<Its> its; std::vector<Slot> slots; int w = 0, h = 0;
	int64_t given = 0, sent = 0, got = 0; bool quit = false, sentAll = false; std::atomic<bool> bad {false}; std::wstring why; std::vector<Out> ready; mutable std::mutex lock; std::condition_variable wake; std::thread giving, taking;
	void hand (); void wait (); void wrong (const wchar_t* what, int code);
};
} // namespace nabbed
