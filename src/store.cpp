#include "store.h"
#include "image.h"
#include <chrono>
#include <cwctype>
#include <set>

namespace nabbed
{
std::wstring keysName (Keys k)
{
	if (!k.vk) return L"Not set"; std::wstring r; for (const auto& [m, n] : {std::pair {MOD_WIN, L"Win"}, {MOD_CONTROL, L"Ctrl"}, {MOD_ALT, L"Alt"}, {MOD_SHIFT, L"Shift"}}) if (k.mod & (UINT)m) r += std::wstring (n) + L" + "; const UINT v = k.vk;
	if (v >= VK_F1 && v <= VK_F24) return r + L"F" + std::to_wstring (v - VK_F1 + 1); if ((v >= '0' && v <= '9') || (v >= 'A' && v <= 'Z')) return r + (wchar_t)v; if (v >= VK_NUMPAD0 && v <= VK_NUMPAD9) return r + L"Num " + std::to_wstring (v - VK_NUMPAD0);
	static const std::pair<UINT, const wchar_t*> N[] = {{VK_SNAPSHOT, L"Print Screen"}, {VK_INSERT, L"Insert"}, {VK_DELETE, L"Delete"}, {VK_HOME, L"Home"}, {VK_END, L"End"}, {VK_PRIOR, L"Page Up"}, {VK_NEXT, L"Page Down"}, {VK_PAUSE, L"Pause"}, {VK_SCROLL, L"Scroll Lock"}, {VK_SPACE, L"Space"}, {VK_LEFT, L"Left"}, {VK_RIGHT, L"Right"}, {VK_UP, L"Up"}, {VK_DOWN, L"Down"}}; for (const auto& [a, n] : N) if (a == v) return r + n;
	wchar_t t[64] = L""; GetKeyNameTextW ((LONG)(MapVirtualKeyW (v, MAPVK_VK_TO_VSC) << 16), t, 64); return r + (*t ? t : (L"Key " + std::to_wstring (v)).c_str ());
}
std::vector<Scene> Settings::firstScenes ()
{
	return {{"Desktop", {{"s1", "screen", "", "Screen"}}}, {"Game", {{"g1", "game", "", "Game"}}}, {"Back in a bit", {{"w1", "words", "BACK IN A BIT", "Words", 0.1, 0.38, 0.8, 0.24}}}};
}
Config Settings::config () const { Config c; c.h = height; c.fps = fps; c.quality = quality == 0 ? 0.5 : quality == 2 ? 1.9 : 1; c.hold = hold; c.onlyGames = onlyGames; c.pointer = pointer; c.whole = whole; c.seconds = std::max (seconds, longer () ? 120 : 0); for (int i = 0; i < CHANNELS; i++) c.track[i] = track[i] && !(i == MUSIC && leaveMusic); c.games = games; c.way = way; for (const auto& s : scenes) for (const auto& x : s.has) if (x.kind == "game" && !x.target.empty ()) c.games.push_back (wide (x.target)); return c; }
json toJson (const Scene& s) { json a = json::array (); for (const auto& x : s.has) a.push_back ({{"id", x.id}, {"kind", x.kind}, {"target", x.target}, {"name", x.name}, {"at", {x.x, x.y, x.w, x.h}}, {"shown", x.shown}, {"locked", x.locked}, {"cut", {x.left, x.top, x.right, x.bottom}}}); return {{"name", s.name}, {"has", a}}; }
bool fromJson (const json& j, Scene& s)
{
	static const std::set<std::string> kinds {"game", "window", "screen", "camera", "picture", "words", "music"}; const auto text = [] (const json& o, const char* n) { const auto i = o.find (n); return i != o.end () && i->is_string () ? i->get<std::string> () : std::string (); }; if (!j.is_object ()) return false; s = {}; s.name = text (j, "name"); if (s.name.empty () || s.name.size () > 200) return false; const auto h = j.find ("has"); if (h == j.end () || !h->is_array ()) return false;
	for (const auto& x : *h) if (x.is_object () && s.has.size () < 40) { Source o; o.id = text (x, "id"); o.kind = text (x, "kind"); o.target = text (x, "target"); o.name = text (x, "name"); if (o.id.empty () || !kinds.count (o.kind)) continue; if (const auto a = x.find ("at"); a != x.end () && a->is_array () && a->size () == 4) { double v[4]; bool ok = true; for (size_t i = 0; i < 4; i++) if ((*a)[i].is_number ()) v[i] = std::clamp ((*a)[i].get<double> (), -4.0, 8.0); else ok = false; if (ok && v[2] > 0.005 && v[3] > 0.005) { o.x = v[0]; o.y = v[1]; o.w = v[2]; o.h = v[3]; } } if (const auto a = x.find ("shown"); a != x.end () && a->is_boolean ()) o.shown = *a; if (const auto a = x.find ("locked"); a != x.end () && a->is_boolean ()) o.locked = *a;
		if (const auto a = x.find ("cut"); a != x.end () && a->is_array () && a->size () == 4) { double v[4]; bool ok = true; for (size_t i = 0; i < 4; i++) if ((*a)[i].is_number ()) v[i] = std::clamp ((*a)[i].get<double> (), 0.0, 0.95); else ok = false; if (ok && v[0] + v[2] <= 0.96 && v[1] + v[3] <= 0.96) { o.left = v[0]; o.top = v[1]; o.right = v[2]; o.bottom = v[3]; } } s.has.push_back (std::move (o)); } return true;
}
json Settings::toJson () const
{
	json k = json::object (), s = json::array (), g = json::array (), c = json::object (); for (int i = 0; i < ACTIONS; i++) k[ACTION[i]] = {keys[i].vk, keys[i].mod}; for (const auto& x : scenes) s.push_back (nabbed::toJson (x)); for (const auto& x : games) g.push_back (utf8 (x)); for (int i = 0; i < CHANNELS; i++) c[CHANNEL[i]] = {{"track", track[i]}, {"loud", loud[i]}, {"mute", mute[i]}};
	return {{"keys", k}, {"layout", 2}, {"twice", twice}, {"scenes", s}, {"games", g}, {"sounds", c}, {"seconds", seconds}, {"height", height}, {"fps", fps}, {"quality", quality}, {"room", room}, {"fit", fit}, {"scene", scene}, {"hold", hold}, {"onlyGames", onlyGames}, {"whole", whole}, {"startup", startup}, {"pointer", pointer}, {"leaveMusic", leaveMusic}, {"tell", tell}, {"sound", sound}, {"welcomed", welcomed}, {"folder", utf8 (folder)}, {"mic", utf8 (mic)}, {"way", way}};
}
void Settings::fromJson (const json& j)
{
	if (j.is_object ())
	{
		const auto flag = [] (const json& o, const char* n, bool& b) { if (const auto i = o.find (n); i != o.end () && i->is_boolean ()) b = *i; }; const auto num = [&] (const char* n, std::initializer_list<int> ok, int lo, int hi, int& v) { if (const auto i = j.find (n); i != j.end () && i->is_number_integer ()) { const auto x = i->get<int64_t> (); if (ok.size () ? std::find (ok.begin (), ok.end (), (int)x) != ok.end () && x == (int)x : x >= lo && x <= hi) v = (int)x; } }; const auto text = [&] (const char* n, std::wstring& s) { if (const auto i = j.find (n); i != j.end () && i->is_string ()) s = wide (i->get<std::string> ()); };
		num ("seconds", {15, 30, 60, 120, 300}, 0, 0, seconds); num ("height", {0, 720, 1080, 1440}, 0, 0, height); num ("fps", {30, 60, 120}, 0, 0, fps); num ("quality", {}, 0, 2, quality); num ("room", {}, 10, 2000, room); num ("fit", {}, 0, 5000, fit); num ("scene", {}, 0, 100, scene); for (auto [n, b] : {std::pair {"hold", &hold}, {"twice", &twice}, {"onlyGames", &onlyGames}, {"whole", &whole}, {"startup", &startup}, {"pointer", &pointer}, {"leaveMusic", &leaveMusic}, {"tell", &tell}, {"sound", &sound}, {"welcomed", &welcomed}}) flag (j, n, *b); text ("folder", folder); text ("mic", mic); { std::wstring q; text ("way", q); if (q == L"windows") way = "windows"; for (const char* o : Change::WAYS) if (q == wide (o)) way = o; } if (!folder.empty () && !fs::path (folder).is_absolute ()) folder.clear ();
		if (const auto k = j.find ("keys"); k != j.end () && k->is_object ()) for (int i = 0; i < ACTIONS; i++) if (const auto q = k->find (ACTION[i]); q != k->end () && q->is_array () && q->size () == 2 && (*q)[0].is_number_unsigned () && (*q)[1].is_number_unsigned () && (*q)[0] < 256 && (*q)[1] < 16) keys[i] = {(*q)[0], (*q)[1]};
		if (const Settings now; j.contains ("keys") && !j.contains ("layout")) { const Keys was[] = {{VK_F10, MOD_ALT}, {VK_F9, MOD_ALT}, {'R', MOD_ALT}, {'M', MOD_ALT}}; if (std::equal (was, was + 4, keys)) std::copy (now.keys, now.keys + 4, keys); } // (the first ones, never changed: they get the new ones)
		if (const auto c = j.find ("sounds"); c != j.end () && c->is_object ()) for (int i = 0; i < CHANNELS; i++) if (const auto q = c->find (i == DESKTOP && !c->contains (CHANNEL[i]) ? "Game" : CHANNEL[i]); q != c->end () && q->is_object ()) { flag (*q, "track", track[i]); flag (*q, "mute", mute[i]); if (const auto l = q->find ("loud"); l != q->end () && l->is_number ()) loud[i] = std::clamp (l->get<float> (), 0.f, 2.f); }
		if (const auto g = j.find ("games"); g != j.end () && g->is_array ()) { games.clear (); for (const auto& x : *g) if (x.is_string () && games.size () < 200) games.push_back (wide (x.get<std::string> ())); } if (const auto s = j.find ("scenes"); s != j.end () && s->is_array ()) { scenes.clear (); for (const auto& x : *s) if (Scene q; scenes.size () < 50 && nabbed::fromJson (x, q)) scenes.push_back (std::move (q)); }
	}
	if (scenes.empty ()) scenes = firstScenes (); scene = std::clamp (scene, 0, (int)scenes.size () - 1);
}

// ---------- Clips ----------
const wchar_t* const Store::TEMP = L"Temp Copies";
int64_t Store::clock () { return std::chrono::duration_cast<std::chrono::seconds> (std::chrono::system_clock::now ().time_since_epoch ()).count (); }
static std::wstring lower (std::wstring t) { if (!t.empty ()) CharLowerBuffW (t.data (), (DWORD)t.size ()); return t; }
std::wstring safeName (std::wstring s)
{
	std::wstring o; for (wchar_t c : s) { if (c < 32 || wcschr (L"<>:\"/\\|?*", c)) c = L' '; if (c != L' ' || (!o.empty () && o.back () != L' ')) o += c; } if (o.size () > 80) o.resize (80); if (!o.empty () && o.back () >= 0xD800 && o.back () < 0xDC00) o.pop_back (); while (!o.empty () && (o.back () == L' ' || o.back () == L'.')) o.pop_back ();
	static const std::set<std::wstring> no {L"con", L"prn", L"aux", L"nul", L"com1", L"com2", L"com3", L"com4", L"lpt1", L"lpt2", L"lpt3"}; return o.empty () || no.count (lower (o)) ? L"Clips" : o;
}
fs::path Store::place (const std::wstring& game, const wchar_t* more, bool alone) const
{
	SYSTEMTIME t; GetLocalTime (&t); wchar_t d[40]; swprintf (d, 40, L" %04d-%02d-%02d %02d.%02d.%02d", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond); const std::wstring g = safeName (game.empty () ? L"Desktop" : game), n = g + d + more; std::error_code no; const fs::path in = folder () / g; fs::path f = in / (n + L".mp4"); for (int i = 2; fs::exists (f, no) || (!alone && std::any_of (list.begin (), list.end (), [&] (const Clip& c) { return at (c) == f; })); i++) f = in / (n + L" (" + std::to_wstring (i) + L").mp4"); return f;
}
static json load (const fs::path& p) { const auto d = readFile (p); return json::parse (d.begin (), d.end (), nullptr, false); }
static void put (const fs::path& p, const json& j) { const auto s = j.dump (1, '\t', false, json::error_handler_t::replace); writeFile (p, {s.begin (), s.end ()}); }
Store::Store (fs::path d, fs::path h) : data (std::move (d)), home (std::move (h))
{
	set.fromJson (load (data / L"settings.json")); const auto j = load (data / L"clips.json"); if (!j.is_array ()) return;
	for (const auto& e : j) try { Clip c; c.id = e.at ("id"); c.name = e.value ("name", ""); c.game = e.value ("game", ""); c.at = e.at ("at"); c.file = wide (e.at ("file").get<std::string> ()); c.length = e.value ("length", 0.0); c.w = e.value ("w", 0); c.h = e.value ("h", 0); c.star = e.value ("star", false); c.whole = e.value ("whole", false); c.size = e.value ("size", (int64_t)0); c.until = e.value ("until", (int64_t)0); if (e.contains ("marks")) c.marks = e["marks"].get<std::vector<double>> (); if (e.contains ("sounds")) c.sounds = e["sounds"].get<std::vector<std::string>> (); if (!c.id.empty () && !c.file.empty ()) list.push_back (std::move (c)); } catch (const json::exception&) { /* a line that makes no sense is left out */ }
}
void Store::keep () const { put (data / L"settings.json", set.toJson ()); }
void Store::keepList () const { json j = json::array (); for (const auto& c : list) { json e {{"id", c.id}, {"name", c.name}, {"game", c.game}, {"at", c.at}, {"file", utf8 (c.file)}, {"length", c.length}, {"w", c.w}, {"h", c.h}, {"size", c.size}, {"sounds", c.sounds}}; if (c.star) e["star"] = true; if (c.whole) e["whole"] = true; if (c.until) e["until"] = c.until; if (!c.marks.empty ()) e["marks"] = c.marks; j.push_back (std::move (e)); } put (data / L"clips.json", j); }
const Clip* Store::find (const std::string& id) const { for (const auto& c : list) if (c.id == id) return &c; return nullptr; }
static std::wstring inside (const fs::path& f, const fs::path& folder) { const auto r = f.lexically_relative (folder); return !r.empty () && *r.begin () != L".." ? r.wstring () : f.wstring (); }
void Store::add (Clip c) { if (c.id.empty ()) c.id = std::to_string (clock ()) + "-" + std::to_string (++made); if (!c.at) c.at = clock (); if (fs::path (c.file).is_absolute ()) c.file = inside (c.file, folder ()); std::error_code no; if (const auto n = fs::file_size (at (c), no); !no) c.size = (int64_t)n; list.insert (list.begin (), std::move (c)); keepList (); }
void Store::change (const Clip& c) { for (auto& x : list) if (x.id == c.id) x = c; keepList (); }
void Store::drop (const std::string& id) { std::erase_if (list, [&] (const Clip& c) { return c.id == id; }); keepList (); }
void Store::look ()
{
	std::error_code no; if (!fs::exists (folder (), no)) return; const size_t before = list.size (); std::erase_if (list, [&] (const Clip& c) { return !fs::exists (at (c), no); }); bool changed = list.size () != before; std::set<std::wstring> here; for (const auto& c : list) here.insert (lower (at (c).wstring ()));
	int n = 0; for (fs::recursive_directory_iterator i (folder (), fs::directory_options::skip_permission_denied, no), end; !no && i != end && n < 20000; i.increment (no), n++)
	{
		if (i.depth () > 2 || i->path ().filename () == TEMP) { i.disable_recursion_pending (); if (i->is_directory (no)) continue; } if (lower (i->path ().extension ().wstring ()) != L".mp4" || i->path ().parent_path ().filename () == TEMP || here.count (lower (i->path ().wstring ()))) continue; WIN32_FILE_ATTRIBUTE_DATA a; if (!GetFileAttributesExW (i->path ().c_str (), GetFileExInfoStandard, &a)) continue; const int64_t t = ((int64_t)a.ftLastWriteTime.dwHighDateTime << 32 | a.ftLastWriteTime.dwLowDateTime) / 10000000 - 11644473600; if (clock () - t < 20) continue; // (it may still be on its way)
		Clip c; c.id = "f" + std::to_string (t) + "-" + std::to_string (std::hash<std::wstring> {} (i->path ().wstring ()) % 1000000007); c.name = utf8 (i->path ().stem ().wstring ()); c.at = t; c.file = inside (i->path (), folder ()); c.game = i.depth () ? utf8 (i->path ().parent_path ().filename ().wstring ()) : ""; c.size = (int64_t)a.nFileSizeHigh << 32 | a.nFileSizeLow; list.push_back (std::move (c)); changed = true;
	}
	std::stable_sort (list.begin (), list.end (), [] (const Clip& a, const Clip& b) { return a.at > b.at; }); if (changed) keepList ();
}
std::vector<std::string> Store::over () const { std::vector<std::string> v; int64_t left = used () - (int64_t)set.room * 1000000000; for (auto i = list.rbegin (); i != list.rend () && left > 0; ++i) if (!i->star && !i->until) { v.push_back (i->id); left -= i->size; } return v; }
bool Store::expire (int64_t t)
{
	std::vector<std::string> gone; std::error_code no; for (const auto& c : list) if (c.until && (c.until <= t || c.until > t + 7200)) { const fs::path f = at (c); if (f.parent_path ().filename () != TEMP) continue; if (fs::remove (f, no) || !fs::exists (f, no)) gone.push_back (c.id); } // (only ever what Nabbed put there itself)
	std::erase_if (list, [&] (const Clip& c) { return std::find (gone.begin (), gone.end (), c.id) != gone.end (); }); if (!gone.empty ()) keepList (); return !gone.empty ();
}
} // namespace nabbed
