// From a picture on the screen to one the encoder takes: NV12, changed by the graphics card.
#pragma once
#include "base.h"
#include <d3d11.h>

namespace nabbed
{
class Change
{
public:
	virtual ~Change () = default;
	// shader: drawn, in one go. video: by the card's own part for it, for where the first won't
	static constexpr const char* WAYS[] = {"shader", "video"}; // (others were tried on a real card beside a heavy game: worked out by D3D12 on a queue of its own, and OBS's, with the encoder on another device. Both got less done)
	static std::unique_ptr<Change> make (const std::string& way, ID3D11Device*, int w, int h, int many, std::wstring& why);
	virtual bool go (ID3D11Texture2D* from, int k) = 0; // into number k. It doesn't wait for the card
	virtual bool wait (int) { return true; } // until it's there. On another thread
	std::vector<Com<ID3D11Texture2D>> to; Com<ID3D11Device> dev; // whose they are, and so the encoder's
};
} // namespace nabbed
