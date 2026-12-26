// How hard the graphics card has it: its memory, and who's using it. Windows counts this itself, and anyone may ask.
#pragma once
#include "base.h"
#include <mutex>

namespace nabbed
{
class Strain
{
public:
	~Strain (); void look (DWORD game); // now and then, on a thread that has the time. game: its process, or 0
	std::wstring now (); // the worst since it was last asked, for the log. Empty if Windows doesn't say
private:
	void *query = nullptr, *used = nullptr, *spill = nullptr, *busy = nullptr; bool tried = false; uint64_t idleWas = 0, allWas = 0; double cpu = 0, cpuMost = 0; double room = 0, most = 0, over = 0, all = 0, games = 0, mine = 0; int n = 0; std::mutex lock;
};
} // namespace nabbed
