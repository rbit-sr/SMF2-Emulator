// Reading the text of level codes and level scripts: numbers the way Flash's
// Number() reads them, comma-terminated value lists and '&'-separated fields.
#pragma once

#include <cstddef>
#include <string_view>
#include <vector>

namespace smf2 {

// Reads a number at the start of text (leading whitespace, a sign and a 0x
// prefix allowed). Returns how many characters it used; 0 if there is none.
size_t readNumber(std::string_view text, double& out);

// Number() on a whole token: "" and anything that is not exactly one number
// become NaN, which as a tile id is "undefined".
double codeNumber(std::string_view token);

// The values of a field, each terminated by a comma (a trailing piece without
// a comma is dropped, as the original loop does).
std::vector<double> codeValues(std::string_view field);

// The pieces between consecutive '&' (text before the first and after the
// last is not part of any field).
std::vector<std::string_view> codeFields(std::string_view code);

} // namespace smf2
