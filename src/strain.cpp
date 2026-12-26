#include "strain.h"
#include <dxgi.h>
#include <pdh.h>
#include <pdhmsg.h>

namespace nabbed
{
static std::vector<std::pair<std::wstring, double>> each (void* counter)
{
	std::vector<std::pair<std::wstring, double>> v; DWORD size = 0, n = 0; if (!counter || PdhGetFormattedCounterArrayW ((PDH_HCOUNTER)counter, PDH_FMT_DOUBLE | PDH_FMT_NOCAP100, &size, &n, nullptr) != (PDH_STATUS)PDH_MORE_DATA) return v; std::vector<char> d (size); auto* a = (PDH_FMT_COUNTERVALUE_ITEM_W*)d.data ();
	if (PdhGetFormattedCounterArrayW ((PDH_HCOUNTER)counter, PDH_FMT_DOUBLE | PDH_FMT_NOCAP100, &size, &n, a) == ERROR_SUCCESS) for (DWORD i = 0; i < n; i++) if (a[i].FmtValue.CStatus == PDH_CSTATUS_VALID_DATA || a[i].FmtValue.CStatus == PDH_CSTATUS_NEW_DATA) v.emplace_back (a[i].szName, a[i].FmtValue.doubleValue); return v;
}
Strain::~Strain () { if (query) PdhCloseQuery ((PDH_HQUERY)query); }
void Strain::look (DWORD game)
{
	if (!tried)
	{
		tried = true; Com<IDXGIFactory> f; Com<IDXGIAdapter> a; if (SUCCEEDED (CreateDXGIFactory (__uuidof (IDXGIFactory), f.out ())) && SUCCEEDED (f->EnumAdapters (0, a.put ()))) { DXGI_ADAPTER_DESC d {}; a->GetDesc (&d); room = (double)d.DedicatedVideoMemory / 1e9; }
		PDH_HQUERY q = nullptr; if (PdhOpenQueryW (nullptr, 0, &q) != ERROR_SUCCESS) return; query = q; const auto add = [&] (const wchar_t* p) { PDH_HCOUNTER c = nullptr; return PdhAddEnglishCounterW (q, p, 0, &c) == ERROR_SUCCESS ? (void*)c : nullptr; }; used = add (L"\\GPU Adapter Memory(*)\\Dedicated Usage"); spill = add (L"\\GPU Adapter Memory(*)\\Shared Usage"); busy = add (L"\\GPU Engine(*)\\Utilization Percentage");
	}
	if (!query || PdhCollectQueryData ((PDH_HQUERY)query) != ERROR_SUCCESS) return; double m = 0, s = 0, t = 0, g = 0, me = 0; for (const auto& [x, v] : each (used)) m = std::max (m, v / 1e9); for (const auto& [x, v] : each (spill)) s = std::max (s, v / 1e9); const auto of = [] (DWORD p) { return L"pid_" + std::to_wstring (p) + L"_"; }; const auto a = of (game), b = of (GetCurrentProcessId ()); for (const auto& [x, v] : each (busy)) { if (x.find (L"engtype_3D") == x.npos) continue; t += v; if (game && x.starts_with (a)) g += v; else if (x.starts_with (b)) me += v; }
	FILETIME fi {}, fk {}, fu {}; double c = 0; if (GetSystemTimes (&fi, &fk, &fu)) { const auto n = [] (const FILETIME& f) { return (uint64_t)f.dwHighDateTime << 32 | f.dwLowDateTime; }; const uint64_t i = n (fi), w = n (fk) + n (fu); if (allWas && w > allWas) c = 100 * (1 - (double)(i - idleWas) / (double)(w - allWas)); idleWas = i; allWas = w; }
	std::lock_guard l (lock); cpu += c; cpuMost = std::max (cpuMost, c); most = std::max (most, m); over = std::max (over, s); all += t; games += g; mine += me; n++;
}
std::wstring Strain::now ()
{
	std::lock_guard l (lock); if (!n || (most <= 0 && all <= 0)) return {}; wchar_t t[300]; swprintf (t, 300, L". The card: %.1f of %.1f GB used and %.1f GB beside it, drawing %.0f in a hundred (the game %.0f, Nabbed %.0f). The processor: %.0f in a hundred, %.0f at most", most, room, over, all / n, games / n, mine / n, cpu / n, cpuMost); cpu = cpuMost = 0; most = over = all = games = mine = 0; n = 0; return t;
}
} // namespace nabbed
