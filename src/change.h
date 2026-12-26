// From a picture on the screen to one the encoder takes. There are several ways through the graphics card, and which one gets
// through beside a game that wants all of it can't be known beforehand: it depends on the card, its driver and Windows. So the
// engine tries them where it matters, and keeps the best (Engine::turn).
#pragma once
#include "base.h"
#include <d3d11.h>

namespace nabbed
{
class Change
{
public:
	virtual ~Change () = default;
	// shader: drawn, in one go. compute: worked out on the part of the card games leave alone (D3D12). apart: OBS's way, with the
	// encoder on a device of its own. copy: as it is, and the encoder changes it. video: the card's own part for it
	static constexpr const char* WAYS[] = {"shader", "compute", "apart", "copy", "video"};
	static std::unique_ptr<Change> make (const std::string& way, ID3D11Device*, int w, int h, int many, std::wstring& why);
	virtual bool go (ID3D11Texture2D* from, int k) = 0; // into number k. It doesn't wait for the card
	virtual bool wait (int) { return true; } // until it's there. On another thread
	std::vector<Com<ID3D11Texture2D>> to; Com<ID3D11Device> dev; bool rgb = false; // dev: whose they are, and so the encoder's. rgb: they aren't changed
};
} // namespace nabbed
