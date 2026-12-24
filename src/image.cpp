#include "image.h"
#include "ui.h"
#include <cstring>
#include <fstream>

namespace nabbed
{
Image crop (const Image& i, Box b)
{
	b = b.cut ({0, 0, i.w, i.h});
	Image o (b.w, b.h);
	for (int y = 0; y < b.h; y++) std::copy_n (&i.px[(size_t)(b.y + y) * i.w + b.x], b.w, &o.px[(size_t)y * b.w]);
	return o;
}

std::vector<uint8_t> encode (const Image& i, Kind k)
{
	if (!i) return {};
	IWICImagingFactory* wic = Ui::get ().wic.p;
	Com<IStream> s; Com<IWICBitmapEncoder> e; Com<IWICBitmapFrameEncode> f; Com<IPropertyBag2> bag; Com<IWICBitmap> b; Com<IWICFormatConverter> to;
	if (FAILED (CreateStreamOnHGlobal (nullptr, TRUE, s.put ())) || FAILED (wic->CreateEncoder (k == Kind::jpg ? GUID_ContainerFormatJpeg : GUID_ContainerFormatPng, nullptr, e.put ()))) return {};
	e->Initialize (s.p, WICBitmapEncoderNoCache);
	if (FAILED (e->CreateNewFrame (f.put (), bag.put ()))) return {};
	if (k == Kind::jpg)
	{
		PROPBAG2 o[2] {}; VARIANT v[2]; wchar_t q[] = L"ImageQuality", sub[] = L"JpegYCrCbSubsampling";
		o[0].pstrName = q; VariantInit (&v[0]); v[0].vt = VT_R4; v[0].fltVal = 0.92f;
		o[1].pstrName = sub; VariantInit (&v[1]); v[1].vt = VT_UI1; v[1].bVal = WICJpegYCrCbSubsampling444; // red text stays sharp
		bag->Write (2, o, v);
	}
	f->Initialize (bag.p); f->SetSize ((UINT)i.w, (UINT)i.h);
	WICPixelFormatGUID g = GUID_WICPixelFormat24bppBGR; f->SetPixelFormat (&g);
	if (FAILED (wic->CreateBitmapFromMemory ((UINT)i.w, (UINT)i.h, GUID_WICPixelFormat32bppBGR, (UINT)i.w * 4, (UINT)(i.px.size () * 4), (BYTE*)i.px.data (), b.put ()))) return {};
	if (FAILED (wic->CreateFormatConverter (to.put ())) || FAILED (to->Initialize (b.p, g, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom))) return {};
	if (FAILED (f->WriteSource (to.p, nullptr)) || FAILED (f->Commit ()) || FAILED (e->Commit ())) return {};
	STATSTG st {}; LARGE_INTEGER zero {}; ULONG got = 0; s->Stat (&st, STATFLAG_NONAME); s->Seek (zero, STREAM_SEEK_SET, nullptr);
	std::vector<uint8_t> out ((size_t)st.cbSize.QuadPart); s->Read (out.data (), (ULONG)out.size (), &got); out.resize (got);
	return out;
}
Image decode (const std::vector<uint8_t>& d, bool clear)
{
	if (d.empty ()) return {};
	IWICImagingFactory* wic = Ui::get ().wic.p;
	Com<IWICStream> s; Com<IWICBitmapDecoder> e; Com<IWICBitmapFrameDecode> f; Com<IWICFormatConverter> to; UINT a = 0, b = 0;
	if (FAILED (wic->CreateStream (s.put ())) || FAILED (s->InitializeFromMemory ((BYTE*)d.data (), (DWORD)d.size ())) || FAILED (wic->CreateDecoderFromStream (s.p, nullptr, WICDecodeMetadataCacheOnDemand, e.put ()))) return {};
	if (FAILED (e->GetFrame (0, f.put ())) || FAILED (wic->CreateFormatConverter (to.put ())) || FAILED (to->Initialize (f.p, GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom))) return {};
	to->GetSize (&a, &b);
	if (!a || !b || (uint64_t)a * b > 400000000) return {};
	Image i ((int)a, (int)b);
	if (FAILED (to->CopyPixels (nullptr, a * 4, (UINT)(i.px.size () * 4), (BYTE*)i.px.data ()))) return {};
	if (!clear) for (auto& p : i.px) p |= 0xFF000000u;
	return i;
}

std::vector<uint8_t> readFile (const fs::path& p) { std::ifstream f (p, std::ios::binary); return {std::istreambuf_iterator<char> (f), {}}; }
bool writeFile (const fs::path& p, const std::vector<uint8_t>& d)
{
	std::error_code no; fs::create_directories (p.parent_path (), no);
	const fs::path part = p.wstring () + L".part"; // whole or not at all
	{ std::ofstream f (part, std::ios::binary | std::ios::trunc); f.write ((const char*)d.data (), (std::streamsize)d.size ()); if (!f.flush ()) { f.close (); fs::remove (part, no); return false; } }
	if (MoveFileExW (part.c_str (), p.c_str (), MOVEFILE_REPLACE_EXISTING)) return true;
	fs::remove (part, no); return false;
}

} // namespace nabbed
