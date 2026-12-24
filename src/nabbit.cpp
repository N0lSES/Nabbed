#include "nabbit.h"
#include "image.h"
#include <nlohmann/json.hpp>
#include <shellapi.h>
#include <shlobj.h>

namespace nabbed
{
std::vector<std::wstring> arguments (const std::wstring& l) { std::vector<std::wstring> v; if (l.find_first_not_of (L' ') == std::wstring::npos) return v; int n = 0; if (LPWSTR* a = CommandLineToArgvW (l.c_str (), &n)) { v.assign (a, a + n); LocalFree (a); } return v; }
std::wstring quoted (const std::wstring& s)
{
	std::wstring r = L"\""; size_t slashes = 0; for (const wchar_t c : s) { if (c == L'\\') { slashes++; continue; } r.append (c == L'"' ? slashes * 2 + 1 : slashes, L'\\'); slashes = 0; r += c; } r.append (slashes * 2, L'\\'); return r + L"\"";
}
static fs::path special (REFKNOWNFOLDERID id) { PWSTR p = nullptr; fs::path r; if (SUCCEEDED (SHGetKnownFolderPath (id, 0, nullptr, &p))) r = p; CoTaskMemFree (p); return r; }
Nabbit Nabbit::find ()
{
	Nabbit n; std::error_code no; const auto there = [&] { return !n.launch.empty () && fs::path (n.launch[0]).is_absolute () && fs::exists (n.launch[0], no); };
	const auto d = readFile (special (FOLDERID_RoamingAppData) / L"Nabbit" / L"nabbit.json"); const auto j = nlohmann::json::parse (d.begin (), d.end (), nullptr, false); // (what it writes about itself when it starts)
	if (j.is_object ()) { if (const auto l = j.find ("launch"); l != j.end () && l->is_array ()) for (const auto& x : *l) if (x.is_string () && n.launch.size () < 4) n.launch.push_back (wide (x.get<std::string> ())); if (const auto c = j.find ("can"); c != j.end () && c->is_array ()) for (const auto& x : *c) if (x.is_string ()) n.can.push_back (x.get<std::string> ()); if (there ()) return n; }
	n = {}; n.can = {"trim", "convert", "compress"}; // one from before that: its right-click menu says where it is, or it's where it installs itself
	wchar_t t[2048]; DWORD z = sizeof t; if (!RegGetValueW (HKEY_CURRENT_USER, L"Software\\Classes\\SystemFileAssociations\\.mp4\\shell\\Nabbit\\shell\\c1trim\\command", nullptr, RRF_RT_REG_SZ, nullptr, t, &z)) { for (const auto& a : arguments (t)) { if (a.rfind (L"--nabbit", 0) == 0) break; n.launch.push_back (a); } if (there ()) return n; }
	for (const auto* f : {L"nabbit", L"Nabbit"}) { n.launch = {(special (FOLDERID_LocalAppData) / L"Programs" / f / L"Nabbit.exe").wstring ()}; if (there ()) return n; }
	return {};
}
bool Nabbit::ask (const wchar_t* flag, const fs::path& file) const
{
	if (launch.empty ()) return false; std::wstring l; for (const auto& a : launch) l += quoted (a) + L" "; l += quoted (flag) + L" " + quoted (file.wstring ()); AllowSetForegroundWindow (ASFW_ANY);
	STARTUPINFOW s {}; s.cb = sizeof s; PROCESS_INFORMATION p {}; if (!CreateProcessW (launch[0].c_str (), l.data (), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &s, &p)) return false; CloseHandle (p.hThread); CloseHandle (p.hProcess); return true;
}
} // namespace nabbed
