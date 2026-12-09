#pragma once

#include <cstddef>
#include <string>
#include <string_view>

namespace turbotoot::unicode {

inline constexpr char32_t replacementCharacter = U'\uFFFD';

// Decodes the code point that starts at byte offset `pos` (which must be less
// than text.size()) and advances `pos` past it. Malformed, overlong or
// truncated sequences decode to U+FFFD and consume a single byte.
char32_t decode(std::string_view text, std::size_t& pos) noexcept;

// Appends the UTF-8 encoding of `cp`, or of U+FFFD if `cp` is not a Unicode
// scalar value.
void append(std::string& out, char32_t cp);

// Returns `text` as well-formed UTF-8 that is safe to draw: malformed
// sequences become U+FFFD, tabs become spaces, CR LF / CR / LS / PS become
// '\n' and all other control characters are dropped.
std::string sanitize(std::string_view text);

// Returns the number of terminal columns `cp` occupies, following wcwidth()
// conventions: 0 for combining marks, format and control characters, 2 for
// East Asian wide and fullwidth characters (which includes emoji with default
// emoji presentation) and 1 for everything else.
int codepointWidth(char32_t cp) noexcept;

// Returns the number of columns `text` occupies: the sum of its code point
// widths, which is how Turbo Vision lays out text on screen.
int displayWidth(std::string_view text) noexcept;

// Returns the byte offset just past the extended grapheme cluster (UAX #29)
// that starts at byte offset `pos`, or text.size() if `pos` is at the end.
std::size_t nextGraphemeBoundary(std::string_view text, std::size_t pos) noexcept;

// Returns the number of extended grapheme clusters in `text`.
std::size_t graphemeCount(std::string_view text) noexcept;

// Returns the Unicode version the built-in property tables were generated from.
std::string_view version() noexcept;

}  // namespace turbotoot::unicode
