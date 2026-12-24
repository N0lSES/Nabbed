// Writing .mp4 files out of pictures and sound that are already packed. Nothing in here needs Windows.
//
// The way of writing is OBS's "hybrid MP4" (GPL-2.0-or-later, https://github.com/obsproject/obs-studio): while it's being
// written, the file is in short pieces that each say what's in them, so a crash or a power cut costs a couple of seconds and
// not the evening. When it's finished, one ordinary index is put at the end and the file becomes an ordinary .mp4.
#pragma once
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

namespace nabbed
{
using Bytes = std::vector<uint8_t>;
using Shared = std::shared_ptr<const Bytes>;
struct Packet // a picture, or a moment of sound
{
	Shared data; int track = 0; // 0: the picture. Then each sound
	int64_t at = 0; // the picture: 90000 a second. Sound: 48000 a second
	bool key = false; // it can be shown without the ones before it
};
struct Shape { int w = 0, h = 0, fps = 60; Bytes sps, pps; std::vector<std::string> sounds; Bytes aac {0x11, 0x90}; }; // aac: what kind of sound (48000 a second, two channels)

// H.264 comes with 00 00 01 between its parts. An .mp4 wants how long each is instead, and the two that say what kind of video it is kept apart.
Bytes unpackPicture (const uint8_t* d, size_t n, Bytes& sps, Bytes& pps, bool& key);

// The sounds in a finished file, in the order they're in it. (Windows lists them backwards, so it isn't asked.)
struct Heard { std::string name; Bytes aac; struct Piece { uint64_t at; uint32_t size; int64_t when; }; std::vector<Piece> pieces; }; // at: where in the file. when: 48000 a second
std::vector<Heard> soundsIn (FILE*); // only 48000 a second AAC. Empty if there's anything it doesn't know

class Mp4
{
public:
	~Mp4 () { if (file) fclose (file); }
	bool open (FILE*, const Shape&); // the file is this one's from now on
	bool add (const Packet&); // in order, for each track
	bool finish (); // false: it couldn't all be written
	double length () const { return tracks.empty () ? 0 : (double)tracks[0].total / 90000; }
	static constexpr int64_t PIECE = 2 * 90000; // how much of it is in each piece
private:
	struct Sample { uint32_t size, lasts; bool key; };
	struct Track
	{
		uint32_t rate = 90000; std::vector<Sample> all; std::vector<std::pair<uint64_t, uint32_t>> chunks; // where each run of samples is, and how many
		std::vector<Packet> waiting; Packet held; bool has = false; int64_t total = 0, first = 0; size_t told = 0;
	};
	bool put (const Bytes&); bool piece (); Bytes moov (bool whole) const; Bytes entry (size_t track) const;
	FILE* file = nullptr; Shape shape; std::vector<Track> tracks; uint64_t at = 0, start = 0; uint32_t pieces = 0; bool bad = false;
};
} // namespace nabbed
