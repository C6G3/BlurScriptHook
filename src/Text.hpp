#pragma once
// Small helpers for text that treat upper and lower case as the same.

#include <string_view>

namespace bsh {

/// Negative, zero or positive, like strcmp.
int compareNoCase(std::string_view a, std::string_view b);

/// True when every word of `words` is somewhere in the text.
bool hasWords(std::string_view text, std::string_view words);

/// Without the spaces, tabs and line ends around it.
std::string_view trimmed(std::string_view text);

/// Takes everything up to `separator` off the front; the rest stays in `text`.
std::string_view takeUntil(std::string_view& text, char separator);

/// How many letters have to be added, removed or replaced to get from one to the other.
int editDistance(std::string_view a, std::string_view b);

} // namespace bsh
