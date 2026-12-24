// Nabbit itself, when it's on this PC: handing it a file.
#pragma once
#include "base.h"

namespace nabbed
{
struct Nabbit
{
	std::vector<std::wstring> launch; std::vector<std::string> can; std::wstring version; // launch: the program, and what goes before a request
	explicit operator bool () const { return !launch.empty (); }
	bool does (const char* what) const { return std::find (can.begin (), can.end (), what) != can.end (); }
	bool ask (const wchar_t* flag, const fs::path& file) const;
	static Nabbit find ();
};
std::vector<std::wstring> arguments (const std::wstring& line); // a command line, apart
std::wstring quoted (const std::wstring&); // so that it comes out the same on the other side
} // namespace nabbed
