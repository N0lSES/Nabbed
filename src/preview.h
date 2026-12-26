// The picture in Nabbed's own window. It's drawn by a thread and a device of its own, that wait for the graphics card as long as it
// takes: the recording only leaves a copy here now and then, and never waits.
#pragma once
#include "stage.h"
#include <d3d11.h>
#include <atomic>
#include <condition_variable>
#include <dxgi1_2.h>
#include <mutex>
#include <optional>
#include <thread>

namespace nabbed
{
class Preview
{
public:
	static std::unique_ptr<Preview> make (ID3D11Device*, int w, int h); ~Preview ();
	bool offer (ID3D11DeviceContext*, ID3D11Texture2D*, HWND, std::optional<Area> chosen); // chosen: gets a frame. False: the last one's still being drawn
	const int w, h; std::atomic<int> shown {0};
private:
	Preview (int a, int b) : w (a), h (b) {} void run (); void draw (HWND, std::optional<Area>); struct Its; std::unique_ptr<Its> its;
	std::mutex lock; std::condition_variable wake; bool quit = false, ready = false; HWND on = nullptr; std::optional<Area> mark; std::thread thread;
};
} // namespace nabbed
