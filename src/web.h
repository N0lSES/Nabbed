// Nabbed's window: one whose pages (ui/) are drawn by the browser part Windows comes with.
#pragma once
#include "store.h"

namespace nabbed::web
{
struct Host
{
	std::function<void (const json&)> heard;
	std::function<std::vector<uint8_t> (const std::string& id, std::wstring& type)> picture;
	std::function<void (bool shown)> sized;
	std::function<void (const std::wstring&)> log;
	fs::path cache;
	std::vector<std::pair<std::wstring, fs::path>> folders; // names the page can play videos from: https://name/
};
void open (Host, const std::wstring& page); // "main", "clips", "trim" or "settings". It's made when opened and gone when closed.
void send (const json&);
bool isOpen ();
void dark (); // the build's own check: nothing's drawn any more, and it has to notice
HWND window ();
void hide (bool);
void close ();
struct Step { std::wstring script; int wait = 1500; std::function<void ()> seen; };
void pictures (const fs::path& folder, std::vector<Step>, std::function<void (int)> done); // the build's own check: how each page looks
} // namespace nabbed::web
