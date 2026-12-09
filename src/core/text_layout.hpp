#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace turbotoot::text {

// A line produced by wrap(): the byte range [begin, end) of the wrapped text.
struct LineSpan {
  std::size_t begin = 0;
  std::size_t end = 0;

  friend bool operator==(const LineSpan&, const LineSpan&) = default;
};

// Breaks `text` into lines that are at most `width` columns wide.
//
// Hard line breaks ('\n') are preserved, so an empty paragraph yields an empty
// line. Lines are broken after spaces, after hyphens and slashes inside words
// and next to wide (CJK) characters; a word that does not fit on a line of
// its own is split between grapheme clusters. Spaces at soft line breaks are
// dropped while indentation at the start of a paragraph is kept. A single
// grapheme cluster wider than `width` still gets a line of its own.
std::vector<LineSpan> wrap(std::string_view text, int width);

// Like wrap(), but returns copies of the lines.
std::vector<std::string> wrapToStrings(std::string_view text, int width);

// Returns the size in bytes of the longest prefix of `text` that fits into
// `width` columns without splitting a grapheme cluster.
std::size_t prefixFitting(std::string_view text, int width) noexcept;

// Returns `text` if it fits into `width` columns, otherwise its longest
// prefix that fits together with a trailing "…".
std::string truncate(std::string_view text, int width);

}  // namespace turbotoot::text
