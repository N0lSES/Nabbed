// Finished clips: reading what was saved, and making something shorter, smaller or another shape out of it.
#pragma once
#include "base.h"
#include <atomic>

namespace nabbed
{
struct ClipInfo { int w = 0, h = 0, fps = 30, sounds = 0; double length = 0; explicit operator bool () const { return w > 0 && length > 0; } };
ClipInfo clipInfo (const fs::path&);
Image frameAt (const fs::path&, double seconds);
std::vector<int16_t> soundOf (const fs::path&, int track, double from, double to);
bool splitSound (const fs::path&, const fs::path& folder, std::atomic<bool>& stop); // each sound but the first as 1.wav, 2.wav…, so they can be heard apart

enum class Cut { wide, tall, square };
struct Part { fs::path from; double a = 0, b = 0; }; // from a to b, in seconds. No b: to its end
struct Make { std::vector<Part> parts; fs::path to; double most = 0; Cut cut = Cut::wide; double centre = 0.5; std::vector<float> loud; }; // most: megabytes, 0 for any size. centre: which part of the picture shows. loud: for each sound but the first. Empty: as they were
struct Plan { int w, h, fps, bitrate; };
Plan planFor (int w, int h, int fps, double seconds, double megabytes, double now); // now: its bits a second as it is
Box cutOf (int w, int h, Cut, double centre);
bool make (const Make&, std::atomic<float>& part, std::atomic<bool>& stop, std::wstring& problem);
void scaleNv12 (const uint8_t* y, const uint8_t* c, size_t stride, Box part, int w, int h, std::vector<uint8_t>& out);
} // namespace nabbed
