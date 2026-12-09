#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace turbotoot::html {

enum class Style : std::uint8_t { Mention, Hashtag, Link, Emphasis, Code };

// A byte range of RichText::text drawn in a particular style.
struct StyledRange {
  std::size_t begin = 0;
  std::size_t end = 0;
  Style style = Style::Link;

  friend bool operator==(const StyledRange&, const StyledRange&) = default;
};

struct Link {
  std::string href;
  Style kind = Style::Link;  // Mention, Hashtag or Link.
  std::size_t begin = 0;     // Byte range of the link text in RichText::text.
  std::size_t end = 0;
};

// Plain text converted from HTML, ready for wrapping and display.
struct RichText {
  // Sanitized UTF-8 without leading or trailing whitespace. Paragraphs are
  // separated by an empty line and <br> becomes '\n'.
  std::string text;
  // Sorted, non-overlapping ranges; text outside of them is plain.
  std::vector<StyledRange> styles;
  // Links in document order.
  std::vector<Link> links;
};

// Converts Mastodon status HTML into readable terminal text. Mentions, hashtags
// and links are kept as styled ranges, the parts of long URLs that Mastodon
// marks as invisible are hidden (with "…" where it shortens them) and lists,
// quotes and preformatted blocks are laid out as text. Unknown markup is
// ignored and malformed input never fails.
RichText toRichText(std::string_view html);

// Equivalent to toRichText(html).text.
std::string toPlainText(std::string_view html);

// Decodes character references such as "&amp;", "&#39;" and "&#x1F418;".
// Unknown or malformed references are kept verbatim.
std::string decodeEntities(std::string_view text);

// Escapes '&', '<', '>', '"' and '\'' for inclusion in HTML.
std::string escape(std::string_view text);

}  // namespace turbotoot::html
