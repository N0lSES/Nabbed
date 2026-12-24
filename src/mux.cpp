#include "mux.h"
#include <algorithm>
#include <cstring>

namespace nabbed
{
namespace
{
struct Out // numbers, the biggest part first, in boxes inside boxes
{
	Bytes b;
	Out& u8 (uint32_t v) { b.push_back ((uint8_t)v); return *this; }
	Out& u16 (uint32_t v) { return u8 (v >> 8).u8 (v); }
	Out& u32 (uint32_t v) { return u16 (v >> 16).u16 (v); }
	Out& u64 (uint64_t v) { return u32 ((uint32_t)(v >> 32)).u32 ((uint32_t)v); }
	Out& text (const char* s) { while (*s) u8 ((uint8_t)*s++); return *this; }
	Out& raw (const Bytes& v) { b.insert (b.end (), v.begin (), v.end ()); return *this; }
	Out& zero (int n) { b.insert (b.end (), (size_t)n, 0); return *this; }
	template <class F> Out& box (const char* name, F fill) { const size_t from = b.size (); u32 (0).text (name); fill (); const uint32_t n = (uint32_t)(b.size () - from); for (int i = 0; i < 4; i++) b[from + (size_t)i] = (uint8_t)(n >> (24 - 8 * i)); return *this; }
	template <class F> Out& full (const char* name, uint32_t version, uint32_t flags, F fill) { return box (name, [&] { u32 (version << 24 | flags); fill (); }); }
	void matrix () { for (const uint32_t v : {0x10000u, 0u, 0u, 0u, 0x10000u, 0u, 0u, 0u, 0x40000000u}) u32 (v); }
};
}

Bytes unpackPicture (const uint8_t* d, size_t n, Bytes& sps, Bytes& pps, bool& key)
{
	Bytes o; o.reserve (n + 16); key = false;
	const auto next = [&] (size_t i) { for (; i + 3 <= n; i++) if (!d[i] && !d[i + 1] && d[i + 2] == 1) return i; return n; };
	for (size_t i = next (0); i < n;)
	{
		const size_t from = i + 3, to = next (from); size_t end = to; while (end > from && !d[end - 1]) end--; // (the zeros before the next one aren't part of it)
		if (end > from)
		{
			const int kind = d[from] & 31;
			if (kind == 7) sps.assign (d + from, d + end); else if (kind == 8) pps.assign (d + from, d + end);
			else if (kind != 9) { if (kind == 5) key = true; const uint32_t k = (uint32_t)(end - from); for (int s = 24; s >= 0; s -= 8) o.push_back ((uint8_t)(k >> s)); o.insert (o.end (), d + from, d + end); }
		}
		i = to;
	}
	return o;
}

bool Mp4::put (const Bytes& d) { if (bad || !file) return false; if (fwrite (d.data (), 1, d.size (), file) != d.size ()) bad = true; at += d.size (); return !bad; }
bool Mp4::open (FILE* f, const Shape& s)
{
	file = f; shape = s; tracks.assign (1 + s.sounds.size (), {}); for (size_t i = 1; i < tracks.size (); i++) tracks[i].rate = 48000;
	if (!file || s.sps.size () < 4 || s.pps.empty ()) return false;
	Out o; o.box ("ftyp", [&] { o.text ("isom").u32 (0x200).text ("isomiso6avc1mp41"); }); start = o.b.size ();
	o.u32 (16).text ("free").zero (8); // (becomes the start of one big box when it's finished)
	return put (o.b) && put (moov (false));
}
bool Mp4::add (const Packet& p)
{
	if (bad || !file || p.track < 0 || (size_t)p.track >= tracks.size () || !p.data) return false;
	Track& t = tracks[(size_t)p.track];
	if (t.has)
	{
		const int64_t lasts = std::clamp<int64_t> (p.at - t.held.at, 1, (int64_t)t.rate * 60); t.all.push_back ({(uint32_t)t.held.data->size (), (uint32_t)lasts, t.held.key || p.track > 0}); t.total += lasts; t.waiting.push_back (std::move (t.held));
		if (!p.track && p.key && t.total - t.first >= PIECE && !piece ()) return false;
	}
	t.held = p; t.has = true; return true;
}
bool Mp4::piece () // what's waiting, with what's in it
{
	size_t bytes = 0; for (const auto& t : tracks) for (const auto& p : t.waiting) bytes += p.data->size (); if (!bytes) return !bad;
	Out o; std::vector<size_t> where (tracks.size ());
	o.box ("moof", [&]
	{
		o.full ("mfhd", 0, 0, [&] { o.u32 (++pieces); });
		for (size_t i = 0; i < tracks.size (); i++)
		{
			Track& t = tracks[i]; if (t.waiting.empty ()) continue;
			o.box ("traf", [&]
			{
				o.full ("tfhd", 0, 0x020000, [&] { o.u32 ((uint32_t)i + 1); });
				o.full ("tfdt", 1, 0, [&] { o.u64 ((uint64_t)t.first); });
				o.full ("trun", 0, 0x000701, [&] { o.u32 ((uint32_t)t.waiting.size ()); where[i] = o.b.size (); o.u32 (0); for (size_t k = t.told; k < t.all.size (); k++) o.u32 (t.all[k].lasts).u32 (t.all[k].size).u32 (t.all[k].key ? 0x02000000 : 0x01010000); });
			});
		}
	});
	const uint64_t from = at; size_t off = o.b.size () + 8;
	for (size_t i = 0; i < tracks.size (); i++)
	{
		Track& t = tracks[i]; if (t.waiting.empty ()) continue; for (int k = 0; k < 4; k++) o.b[where[i] + (size_t)k] = (uint8_t)(off >> (24 - 8 * k));
		t.chunks.push_back ({from + off, (uint32_t)t.waiting.size ()}); for (const auto& p : t.waiting) off += p.data->size ();
	}
	o.u32 ((uint32_t)bytes + 8).text ("mdat"); if (!put (o.b)) return false;
	for (auto& t : tracks) { for (const auto& p : t.waiting) if (!put (*p.data)) return false; t.waiting.clear (); t.told = t.all.size (); t.first = t.total; }
	fflush (file); return !bad;
}
Bytes Mp4::entry (size_t i) const // what kind of video or sound it is
{
	Out o;
	if (!i) o.box ("avc1", [&]
	{
		o.zero (6).u16 (1).zero (16).u16 ((uint32_t)shape.w).u16 ((uint32_t)shape.h).u32 (0x480000).u32 (0x480000).u32 (0).u16 (1).zero (32).u16 (24).u16 (0xFFFF);
		o.box ("avcC", [&] { o.u8 (1).u8 (shape.sps[1]).u8 (shape.sps[2]).u8 (shape.sps[3]).u8 (0xFF).u8 (0xE1).u16 ((uint32_t)shape.sps.size ()).raw (shape.sps).u8 (1).u16 ((uint32_t)shape.pps.size ()).raw (shape.pps); if (shape.sps[1] >= 100) o.u8 (0xFD).u8 (0xF8).u8 (0xF8).u8 (0); });
		o.box ("colr", [&] { o.text ("nclx").u16 (1).u16 (1).u16 (1).u8 (0); });
	});
	else o.box ("mp4a", [&]
	{
		o.zero (6).u16 (1).zero (8).u16 (2).u16 (16).zero (4).u32 (48000u << 16); const uint32_t n = (uint32_t)shape.aac.size ();
		o.full ("esds", 0, 0, [&] { o.u8 (3).u8 (23 + n).u16 (0).u8 (0).u8 (4).u8 (15 + n).u8 (0x40).u8 (0x15).zero (3).u32 (160000).u32 (160000).u8 (5).u8 (n).raw (shape.aac).u8 (6).u8 (1).u8 (2); });
	});
	return o.b;
}
Bytes Mp4::moov (bool whole) const
{
	Out o; const auto inMs = [] (const Track& t) { return (uint64_t)t.total * 1000 / t.rate; }; uint64_t most = 0; if (whole) for (const auto& t : tracks) most = std::max (most, inMs (t));
	o.box ("moov", [&]
	{
		o.full ("mvhd", 1, 0, [&] { o.u64 (0).u64 (0).u32 (1000).u64 (most).u32 (0x10000).u16 (0x100).zero (10); o.matrix (); o.zero (24).u32 ((uint32_t)tracks.size () + 1); });
		for (size_t i = 0; i < tracks.size (); i++) o.box ("trak", [&]
		{
			const Track& t = tracks[i];
			o.full ("tkhd", 1, i > 1 ? 2 : 3, [&] { o.u64 (0).u64 (0).u32 ((uint32_t)i + 1).u32 (0).u64 (whole ? inMs (t) : 0).zero (8).u16 (0).u16 (i ? 1 : 0).u16 (i ? 0x100 : 0).u16 (0); o.matrix (); o.u32 (i ? 0 : (uint32_t)shape.w << 16).u32 (i ? 0 : (uint32_t)shape.h << 16); }); // (players play the first sound: the rest are there, switched off)
			o.box ("mdia", [&]
			{
				o.full ("mdhd", 1, 0, [&] { o.u64 (0).u64 (0).u32 (t.rate).u64 (whole ? (uint64_t)t.total : 0).u16 (0x55C4).u16 (0); });
				o.full ("hdlr", 0, 0, [&] { o.u32 (0).text (i ? "soun" : "vide").zero (12).text (i ? shape.sounds[i - 1].c_str () : "Picture").u8 (0); });
				o.box ("minf", [&]
				{
					if (i) o.full ("smhd", 0, 0, [&] { o.u32 (0); }); else o.full ("vmhd", 0, 1, [&] { o.zero (8); });
					o.box ("dinf", [&] { o.full ("dref", 0, 0, [&] { o.u32 (1).full ("url ", 0, 1, [] {}); }); });
					o.box ("stbl", [&]
					{
						o.full ("stsd", 0, 0, [&] { o.u32 (1).raw (entry (i)); });
						std::vector<std::pair<uint32_t, uint32_t>> runs, sets; if (whole) { for (const auto& s : t.all) if (!runs.empty () && runs.back ().second == s.lasts) runs.back ().first++; else runs.push_back ({1, s.lasts}); for (size_t k = 0; k < t.chunks.size (); k++) if (sets.empty () || sets.back ().second != t.chunks[k].second) sets.push_back ({(uint32_t)k + 1, t.chunks[k].second}); }
						o.full ("stts", 0, 0, [&] { o.u32 ((uint32_t)runs.size ()); for (const auto& [n, d] : runs) o.u32 (n).u32 (d); });
						if (!i && whole) o.full ("stss", 0, 0, [&] { uint32_t n = 0; for (const auto& s : t.all) n += s.key; o.u32 (n); for (size_t k = 0; k < t.all.size (); k++) if (t.all[k].key) o.u32 ((uint32_t)k + 1); });
						o.full ("stsc", 0, 0, [&] { o.u32 ((uint32_t)sets.size ()); for (const auto& [f, n] : sets) o.u32 (f).u32 (n).u32 (1); });
						o.full ("stsz", 0, 0, [&] { o.u32 (0).u32 (whole ? (uint32_t)t.all.size () : 0); if (whole) for (const auto& s : t.all) o.u32 (s.size); });
						o.full ("co64", 0, 0, [&] { o.u32 (whole ? (uint32_t)t.chunks.size () : 0); if (whole) for (const auto& c : t.chunks) o.u64 (c.first); });
					});
				});
			});
		});
		if (!whole) o.box ("mvex", [&] { for (size_t i = 0; i < tracks.size (); i++) o.full ("trex", 0, 0, [&] { o.u32 ((uint32_t)i + 1).u32 (1).u32 (0).u32 (0).u32 (0); }); });
	});
	return o.b;
}
bool Mp4::finish ()
{
	if (!file) return false;
	for (size_t i = 0; i < tracks.size (); i++) if (Track& t = tracks[i]; t.has) { const uint32_t lasts = i ? 1024 : (uint32_t)(90000 / std::max (1, shape.fps)); t.all.push_back ({(uint32_t)t.held.data->size (), lasts, t.held.key || i > 0}); t.total += lasts; t.waiting.push_back (std::move (t.held)); t.has = false; }
	if (!tracks[0].total) bad = true;
	if (piece ())
	{
		const uint64_t end = at; if (put (moov (true)))
		{
			Out o; o.u32 (1).text ("mdat").u64 (end - start); fflush (file); // everything up to the index is one box now
			if (fseek (file, (long)start, SEEK_SET) || fwrite (o.b.data (), 1, 16, file) != 16) bad = true;
		}
	}
	const bool shut = !fclose (file); file = nullptr; return shut && !bad;
}

// ---------- Reading ----------
namespace
{
struct In // one box, and what's inside it
{
	const uint8_t* d = nullptr; size_t n = 0;
	uint32_t u32 (size_t i) const { return i + 4 <= n ? (uint32_t)d[i] << 24 | (uint32_t)d[i + 1] << 16 | (uint32_t)d[i + 2] << 8 | d[i + 3] : 0; } uint64_t u64 (size_t i) const { return (uint64_t)u32 (i) << 32 | u32 (i + 4); }
	In rest (size_t from) const { return from <= n ? In {d + from, n - from} : In {}; }
	In find (const char* name, size_t which = 0) const { for (size_t i = 0; i + 8 <= n;) { const size_t k = u32 (i); if (k < 8 || k > n - i) break; if (!memcmp (d + i + 4, name, 4) && !which--) return {d + i + 8, k - 8}; i += k; } return {}; }
	explicit operator bool () const { return d != nullptr; }
};
bool jump (FILE* f, uint64_t to)
{
#ifdef _WIN32
	return !_fseeki64 (f, (int64_t)to, SEEK_SET);
#else
	return !fseeko (f, (off_t)to, SEEK_SET);
#endif
}
}
std::vector<Heard> soundsIn (FILE* f)
{
	Bytes m; uint64_t after = 0; for (uint64_t at = 0;;) { uint8_t h[16]; if (!jump (f, at) || fread (h, 1, 8, f) != 8) return {}; const In b {h, 16}; uint64_t k = b.u32 (0); size_t head = 8; if (k == 1) { if (fread (h + 8, 1, 8, f) != 8) return {}; k = b.u64 (8); head = 16; } if (k < head) return {}; if (!memcmp (h + 4, "moov", 4)) { if (k > 400000000) return {}; m.resize ((size_t)k - head); if (fread (m.data (), 1, m.size (), f) != m.size ()) return {}; after = at + k; break; } at += k; }
	std::vector<Heard> all; std::vector<uint32_t> ids; const In moov {m.data (), m.size ()};
	for (size_t t = 0;; t++)
	{
		const In trak = moov.find ("trak", t); if (!trak) break; const In media = trak.find ("mdia"), kind = media.find ("hdlr"), rate = media.find ("mdhd"), table = media.find ("minf").find ("stbl"); if (kind.n < 25 || memcmp (kind.d + 8, "soun", 4)) continue;
		const In what = table.find ("stsd").rest (8).find ("mp4a").rest (28).find ("esds"), lasts = table.find ("stts"), sizes = table.find ("stsz"), sets = table.find ("stsc"), far = table.find ("co64"), near_ = table.find ("stco"); if (!what || !lasts || !sizes || !sets || !(far || near_) || !rate || rate.u32 (rate.d[0] ? 20 : 12) != 48000) return {};
		Heard h; h.name.assign ((const char*)kind.d + 24, strnlen ((const char*)kind.d + 24, kind.n - 24)); for (size_t i = 4; i + 2 < what.n;) { const uint8_t tag = what.d[i++]; size_t len = 0; while (i < what.n) { const uint8_t b = what.d[i++]; len = len << 7 | (b & 127); if (!(b & 128)) break; } if (tag == 3) i += 3; else if (tag == 4) i += 13; else { if (tag == 5 && len && len <= what.n - i) h.aac.assign (what.d + i, what.d + i + len); break; } } if (h.aac.empty ()) return {};
		const uint32_t same = sizes.u32 (4), many = sizes.u32 (8), chunks = (far ? far : near_).u32 (4), runs = sets.u32 (4), times = lasts.u32 (4); if ((!same && sizes.n < 12 + (size_t)many * 4) || many > 100000000) return {}; h.pieces.reserve (many); uint32_t run = 0, time = 0, left = lasts.u32 (8); int64_t when = 0;
		for (uint32_t c = 0; c < chunks && h.pieces.size () < many; c++) { while (run + 1 < runs && sets.u32 (8 + (size_t)(run + 1) * 12) <= c + 1) run++; uint64_t at = far ? far.u64 (8 + (size_t)c * 8) : near_.u32 (8 + (size_t)c * 4); for (uint32_t k = sets.u32 (12 + (size_t)run * 12); k && h.pieces.size () < many; k--) { const uint32_t z = same ? same : sizes.u32 (12 + h.pieces.size () * 4); h.pieces.push_back ({at, z, when}); at += z; while (!left && time + 1 < times) left = lasts.u32 (8 + (size_t)++time * 8); when += lasts.u32 (12 + (size_t)time * 8); if (left) left--; } }
		if (h.pieces.size () != many) return {};
		const In id = trak.find ("tkhd"); ids.push_back (id ? id.u32 (id.d[0] ? 20 : 12) : 0); all.push_back (std::move (h));
	}
	if (all.empty () || !moov.find ("mvex")) return all;
	for (uint64_t at = after;;) // it was never finished (a crash): what's in it is said a piece at a time
	{
		uint8_t b[8]; if (!jump (f, at) || fread (b, 1, 8, f) != 8) break; const uint64_t k = In {b, 8}.u32 (0); if (k < 8) break;
		if (!memcmp (b + 4, "moof", 4) && k < 100000000)
		{
			Bytes d ((size_t)k - 8); if (fread (d.data (), 1, d.size (), f) != d.size ()) break; const In moof {d.data (), d.size ()};
			for (size_t t = 0;; t++)
			{
				const In part = moof.find ("traf", t), head = part.find ("tfhd"), from = part.find ("tfdt"), run = part.find ("trun"); if (!part) break; if (!head || !from || !run || (run.u32 (0) & 0xFFFFFF) != 0x701 || from.d[0] != 1) continue;
				for (size_t i = 0; i < all.size (); i++) if (ids[i] == head.u32 (4)) { uint64_t a = at + run.u32 (8); int64_t when = (int64_t)from.u64 (4); const uint32_t many = run.u32 (4); if (run.n < 12 + (size_t)many * 12) break; for (uint32_t q = 0; q < many; q++) { const uint32_t z = run.u32 (16 + (size_t)q * 12); all[i].pieces.push_back ({a, z, when}); a += z; when += run.u32 (12 + (size_t)q * 12); } }
			}
		}
		at += k;
	}
	return all;
}
} // namespace nabbed
