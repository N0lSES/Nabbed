// What shows over a game: a note when something's saved, and a small menu. Neither takes the keyboard or the mouse from it.
#pragma once
#include "ui.h"
#include "capture.h"

namespace nabbed
{
struct Spot { Box box; float scale = 1; }; Spot spotFor (HWND game); // the screen the game's on, or the one with the pointer
class Note : public Surface
{
public:
	Note (std::wstring h, std::wstring t, Image i) : head (std::move (h)), text (std::move (t)), look (std::move (i)) {}
	bool show (const Spot&); void setUp (float z) { s = z; } Box size () const { return {0, 0, (int)(380 * s), (int)(82 * s)}; }
protected:
	void paint (Canvas&) override; void newTarget () override { shown = {}; } bool message (UINT, WPARAM, LPARAM, LRESULT&) override;
private:
	std::wstring head, text; Image look; Com<ID2D1Bitmap> shown;
};
class Dot : public Surface // it's recording
{
public:
	bool show (const Spot&); void setUp (float z) { s = z; } void say (std::wstring t) { if (t != text) { text = std::move (t); redraw (); } } Box size () const { return {0, 0, (int)(128 * s), (int)(34 * s)}; }
protected:
	void paint (Canvas&) override; bool message (UINT, WPARAM, LPARAM, LRESULT&) override;
private:
	std::wstring text = L"0:00";
};
class Menu : public Surface
{
public:
	struct Row { std::wstring name, keys; std::function<void ()> go; };
	Menu (std::vector<Row> r, std::wstring how, std::function<void ()> c) : rows (std::move (r)), hint (std::move (how)), gone (std::move (c)) {}
	bool show (const Spot&, bool byClock); void setUp (float z) { s = z; } Box size () const { return {0, 0, (int)(560 * s), (int)((52 + 48 * (float)rows.size ()) * s) + 2}; } void step (int by); void enter (); // byClock: it was asked for next to the clock
protected:
	void paint (Canvas&) override; void moved () override; bool message (UINT, WPARAM, LPARAM, LRESULT&) override; void closed () override { if (gone) gone (); }
private:
	std::vector<Row> rows; std::wstring hint; std::function<void ()> gone; size_t at = 0; bool clock = false;
};
} // namespace nabbed
