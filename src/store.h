// What's kept: settings, scenes, and the list of clips.
#pragma once
#include "engine.h"
#include <nlohmann/json.hpp>

namespace nabbed
{
using json = nlohmann::json;
struct Keys { UINT vk = 0, mod = 0; bool operator== (const Keys&) const = default; };
std::wstring keysName (Keys); // "Alt + F10"
enum Action { SAVE, SAVE2, RECORD, MARK, MUTE, NEXT, MENU, PAUSE, ACTIONS };
inline const char* const ACTION[] = {"save", "save2", "record", "mark", "mute", "next", "menu", "pause"};

struct Settings
{
	Keys keys[ACTIONS] = {{VK_F9, MOD_ALT}, {}, {VK_F10, MOD_ALT}, {VK_F11, MOD_ALT}, {}, {}, {'N', MOD_ALT}, {}};
	int seconds = 30, height = 1080, fps = 60, quality = 1, room = 50, fit = 10, scene = 0; // height: 0 for as big as the screen. room: GB
	bool longer () const { return (twice && seconds < 120) || keys[SAVE2].vk; } // the last 2 minutes may be asked for
	bool twice = true, hold = true, onlyGames = false, whole = false, startup = true, pointer = true, leaveMusic = false, tell = true, sound = true, welcomed = false; bool track[CHANNELS] {true, true, true, true}; float loud[CHANNELS] {1, 1, 1, 1}; bool mute[CHANNELS] {}; std::wstring folder, mic; std::string way; // way: Config::way
	std::vector<Scene> scenes; std::vector<std::wstring> games;
	json toJson () const; void fromJson (const json&); Config config () const; static std::vector<Scene> firstScenes ();
};
json toJson (const Scene&); bool fromJson (const json&, Scene&);

struct Clip
{
	std::string id, name, game; int64_t at = 0; std::wstring file; double length = 0; int w = 0, h = 0; bool star = false, whole = false; int64_t size = 0, until = 0; std::vector<double> marks; std::vector<std::string> sounds; // file: its place in the folder. at: seconds since 1970. until: a copy made to paste or send, and when it goes
};
std::wstring safeName (std::wstring); // something a folder or file can be called
class Store
{
public:
	Store (fs::path data, fs::path home);
	Settings set; void keep () const;
	fs::path folder () const { return set.folder.empty () ? home : fs::path (set.folder); }
	fs::path at (const Clip& c) const { return fs::path (c.file).is_absolute () ? fs::path (c.file) : folder () / c.file; }
	fs::path place (const std::wstring& game, const wchar_t* more = L"", bool alone = false) const; // alone: from another thread, so only the disk is looked at. where a new one goes. Nothing's there yet
	const std::vector<Clip>& all () const { return list; } // newest first
	const Clip* find (const std::string& id) const; void add (Clip); void change (const Clip&); void drop (const std::string& id);
	void look (); // what's really in the folder
	int64_t used () const { int64_t n = 0; for (const auto& c : list) n += c.size; return n; }
	std::vector<std::string> over () const; // what would have to go for the rest to fit: the oldest without a star
	bool expire (int64_t now); static int64_t clock (); static const wchar_t* const TEMP; const fs::path data;
private:
	fs::path home; std::vector<Clip> list; mutable int made = 0; void keepList () const;
};
} // namespace nabbed
