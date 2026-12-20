#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace openbf2 { namespace modernmenu {

// Builds a TrueType font from the outlines of `typeface` in an uncompressed swf. False when the
// movie does not have them.
bool buildMovieFont(const std::string& swf, const char* typeface, std::vector<uint8_t>& out);

} }
