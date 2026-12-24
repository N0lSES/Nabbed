// Pictures: cutting them, and reading and writing files.
#pragma once
#include "base.h"

namespace nabbed
{
Image crop (const Image&, Box);
enum class Kind { png, jpg };
std::vector<uint8_t> encode (const Image&, Kind);
Image decode (const std::vector<uint8_t>&, bool clear = false); // clear: keep how see-through each pixel is
std::vector<uint8_t> readFile (const fs::path&);
bool writeFile (const fs::path&, const std::vector<uint8_t>&);
} // namespace nabbed
