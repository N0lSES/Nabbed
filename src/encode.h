// Packing pictures and sound small enough to keep: Windows' own H.264 and AAC, on the graphics card where there is one for it.
#pragma once
#include "base.h"
#include "mux.h"
#include <d3d11.h>
#include <mfidl.h>
#include <mfobjects.h>
#include <mftransform.h>
#include <deque>
#include <map>

namespace nabbed
{
bool startMedia (); // Windows' video parts. False if this Windows hasn't got them
void toNv12 (const uint32_t* px, size_t stride, int w, int h, uint8_t* out); // stride: pixels from one row to the next. out: w × h × 3 / 2

class Pack // pictures to H.264
{
public:
	struct Want { int w = 1920, h = 1080, fps = 60, bits = 20000000; };
	static std::unique_ptr<Pack> make (ID3D11Device*, Want, int skip = 0); // skip: how many ways of doing it have already gone wrong. Null when none are left
	static std::unique_ptr<Pack> with (ID3D11Device*, Want, IMFTransform*); // this one, and no other
	~Pack ();
	std::wstring why; // what went wrong
	static std::wstring tried; // the ones that wouldn't start
	bool worked () const { return made > 30; }
	bool card = false; std::wstring name; Bytes sps, pps; // sps, pps: known once the first picture is out
	bool give (ID3D11Texture2D* picture, int64_t n); // BGRA, the size it was made for. n: which picture this is. False if it's too busy, and this one's left out
	std::vector<Packet> take (); // what's ready
	void key () { wantKey = true; } // the next one can start a video
	bool broken () { if (!bad && given > 90 + made + (int64_t)waiting.size ()) wrong (L"nothing came out", S_OK); return bad; } // (nothing's coming out)
private:
	void wrong (const wchar_t* what, HRESULT); bool start (ID3D11Device*, IMFTransform*); void pump (); bool out (); Com<IMFSample> sample (ID3D11Texture2D*);
	Want want; Com<ID3D11Device> dev; Com<ID3D11DeviceContext> ctx; Com<IMFTransform> t; Com<IMFMediaEventGenerator> events; Com<IMFDXGIDeviceManager> manager; std::deque<std::pair<Com<IMFSample>, int64_t>> waiting; int needs = 0; bool bad = false, wantKey = true, own = false; int64_t given = 0, made = 0; DWORD size = 0; std::vector<Packet> ready;
	Com<ID3D11VideoDevice> vd; Com<ID3D11VideoContext> vc; Com<ID3D11VideoProcessorEnumerator> ve; Com<ID3D11VideoProcessor> vp; struct Slot { Com<ID3D11Texture2D> tex; Com<ID3D11VideoProcessorOutputView> view; }; std::vector<Slot> slots; size_t at = 0; std::map<ID3D11Texture2D*, Com<ID3D11VideoProcessorInputView>> from; Com<ID3D11Texture2D> read;
};

class Voice // sound to AAC, 1024 moments at a time
{
public:
	static std::unique_ptr<Voice> make (int bits = 160000);
	std::vector<Bytes> give (const int16_t*, size_t frames); // two channels, one after the other
private:
	Com<IMFTransform> t; int64_t at = 0; DWORD size = 0;
};
} // namespace nabbed
