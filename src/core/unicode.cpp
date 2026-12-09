#include "core/unicode.hpp"

#include <algorithm>
#include <cstdint>
#include <span>

namespace turbotoot::unicode {
namespace {

struct CodepointRange {
  char32_t first;
  char32_t last;
};

template <typename T>
struct PropertyRange {
  char32_t first;
  char32_t last;
  T value;
};

enum class GraphemeBreak : std::uint8_t {
  Other,
  CR,
  LF,
  Control,
  Extend,
  ZWJ,
  RegionalIndicator,
  Prepend,
  SpacingMark,
  L,
  V,
  T,
  LV,
  LVT,
};

enum class IndicConjunctBreak : std::uint8_t { None, Consonant, Extend, Linker };

#include "core/unicode_tables.inc"

bool contains(std::span<const CodepointRange> ranges, char32_t cp) noexcept {
  auto it = std::upper_bound(ranges.begin(), ranges.end(), cp,
                             [](char32_t c, const CodepointRange& r) { return c < r.first; });
  return it != ranges.begin() && cp <= std::prev(it)->last;
}

template <typename T>
T lookup(std::span<const PropertyRange<T>> ranges, char32_t cp, T fallback) noexcept {
  auto it = std::upper_bound(ranges.begin(), ranges.end(), cp,
                             [](char32_t c, const PropertyRange<T>& r) { return c < r.first; });
  if (it != ranges.begin() && cp <= std::prev(it)->last) return std::prev(it)->value;
  return fallback;
}

GraphemeBreak graphemeBreakOf(char32_t cp) noexcept {
  constexpr char32_t hangulFirst = 0xAC00, hangulLast = 0xD7A3, hangulTCount = 28;
  if (cp >= hangulFirst && cp <= hangulLast)
    return (cp - hangulFirst) % hangulTCount == 0 ? GraphemeBreak::LV : GraphemeBreak::LVT;
  return lookup<GraphemeBreak>(graphemeBreakRanges, cp, GraphemeBreak::Other);
}

IndicConjunctBreak indicConjunctBreakOf(char32_t cp) noexcept {
  return lookup<IndicConjunctBreak>(indicConjunctBreakRanges, cp, IndicConjunctBreak::None);
}

bool isExtendedPictographic(char32_t cp) noexcept {
  return contains(extendedPictographicRanges, cp);
}

bool isControlLike(GraphemeBreak gb) noexcept {
  return gb == GraphemeBreak::Control || gb == GraphemeBreak::CR || gb == GraphemeBreak::LF;
}

// Tracks the context that the non-pairwise rules GB9c, GB11 and GB12/13 need
// while scanning forward through a single grapheme cluster.
class ClusterState {
 public:
  explicit ClusterState(char32_t first) noexcept : previous_(graphemeBreakOf(first)) {
    advance(first, previous_);
  }

  // Returns true if there is a grapheme cluster boundary before `cp`.
  bool breaksBefore(char32_t cp, GraphemeBreak current) const noexcept {
    using enum GraphemeBreak;
    if (previous_ == CR && current == LF) return false;                         // GB3
    if (isControlLike(previous_) || isControlLike(current)) return true;        // GB4, GB5
    if (previous_ == L && (current == L || current == V || current == LV || current == LVT))
      return false;                                                            // GB6
    if ((previous_ == LV || previous_ == V) && (current == V || current == T)) return false;  // GB7
    if ((previous_ == LVT || previous_ == T) && current == T) return false;     // GB8
    if (current == Extend || current == ZWJ) return false;                     // GB9
    if (current == SpacingMark) return false;                                  // GB9a
    if (previous_ == Prepend) return false;                                    // GB9b
    if (conjunct_ == Conjunct::Linked &&
        indicConjunctBreakOf(cp) == IndicConjunctBreak::Consonant)
      return false;                                                            // GB9c
    if (emoji_ == Emoji::Joined && isExtendedPictographic(cp)) return false;   // GB11
    if (previous_ == RegionalIndicator && current == RegionalIndicator)
      return regionalIndicators_ % 2 == 0;                                     // GB12, GB13
    return true;                                                               // GB999
  }

  void advance(char32_t cp, GraphemeBreak current) noexcept {
    if (isExtendedPictographic(cp))
      emoji_ = Emoji::Pictographic;
    else if (emoji_ == Emoji::Pictographic && current == GraphemeBreak::ZWJ)
      emoji_ = Emoji::Joined;
    else if (emoji_ != Emoji::Pictographic || current != GraphemeBreak::Extend)
      emoji_ = Emoji::None;

    regionalIndicators_ =
        current == GraphemeBreak::RegionalIndicator ? regionalIndicators_ + 1 : 0;

    switch (indicConjunctBreakOf(cp)) {
      case IndicConjunctBreak::Consonant: conjunct_ = Conjunct::Consonant; break;
      case IndicConjunctBreak::Linker:
        if (conjunct_ != Conjunct::None) conjunct_ = Conjunct::Linked;
        break;
      case IndicConjunctBreak::Extend: break;
      case IndicConjunctBreak::None: conjunct_ = Conjunct::None; break;
    }

    previous_ = current;
  }

 private:
  // GB11: ExtPict Extend* ZWJ × ExtPict
  enum class Emoji : std::uint8_t { None, Pictographic, Joined };
  // GB9c: Consonant [Extend Linker]* Linker [Extend Linker]* × Consonant
  enum class Conjunct : std::uint8_t { None, Consonant, Linked };

  GraphemeBreak previous_;
  Emoji emoji_ = Emoji::None;
  Conjunct conjunct_ = Conjunct::None;
  int regionalIndicators_ = 0;
};

}  // namespace

char32_t decode(std::string_view text, std::size_t& pos) noexcept {
  const auto lead = static_cast<unsigned char>(text[pos]);
  if (lead < 0x80) {
    ++pos;
    return lead;
  }
  std::size_t length = 0;
  char32_t cp = 0, minimum = 0;
  if ((lead & 0xE0) == 0xC0) {
    length = 2, cp = lead & 0x1F, minimum = 0x80;
  } else if ((lead & 0xF0) == 0xE0) {
    length = 3, cp = lead & 0x0F, minimum = 0x800;
  } else if ((lead & 0xF8) == 0xF0) {
    length = 4, cp = lead & 0x07, minimum = 0x10000;
  } else {
    ++pos;
    return replacementCharacter;
  }
  if (text.size() - pos < length) {
    ++pos;
    return replacementCharacter;
  }
  for (std::size_t i = 1; i < length; ++i) {
    const auto c = static_cast<unsigned char>(text[pos + i]);
    if ((c & 0xC0) != 0x80) {
      ++pos;
      return replacementCharacter;
    }
    cp = (cp << 6) | (c & 0x3F);
  }
  if (cp < minimum || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) {
    ++pos;
    return replacementCharacter;
  }
  pos += length;
  return cp;
}

void append(std::string& out, char32_t cp) {
  if (cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) cp = replacementCharacter;
  auto put = [&](char32_t bits) { out.push_back(static_cast<char>(bits)); };
  if (cp < 0x80) {
    put(cp);
  } else if (cp < 0x800) {
    put(0xC0 | (cp >> 6));
    put(0x80 | (cp & 0x3F));
  } else if (cp < 0x10000) {
    put(0xE0 | (cp >> 12));
    put(0x80 | ((cp >> 6) & 0x3F));
    put(0x80 | (cp & 0x3F));
  } else {
    put(0xF0 | (cp >> 18));
    put(0x80 | ((cp >> 12) & 0x3F));
    put(0x80 | ((cp >> 6) & 0x3F));
    put(0x80 | (cp & 0x3F));
  }
}

std::string sanitize(std::string_view text) {
  std::string out;
  out.reserve(text.size());
  for (std::size_t pos = 0; pos < text.size();) {
    const char32_t cp = decode(text, pos);
    if (cp == U'\t') {
      out.push_back(' ');
    } else if (cp == U'\r') {
      if (pos < text.size() && text[pos] == '\n') ++pos;
      out.push_back('\n');
    } else if (cp == U'\n' || cp == U'\u2028' || cp == U'\u2029') {
      out.push_back('\n');
    } else if (cp >= 0x20 && (cp < 0x7F || cp >= 0xA0)) {
      append(out, cp);
    }
  }
  return out;
}

int codepointWidth(char32_t cp) noexcept {
  if (cp < 0x20 || (cp >= 0x7F && cp < 0xA0)) return 0;
  if (cp < 0x300) return 1;
  if (contains(zeroWidthRanges, cp)) return 0;
  if (contains(wideRanges, cp)) return 2;
  return 1;
}

int displayWidth(std::string_view text) noexcept {
  int width = 0;
  for (std::size_t pos = 0; pos < text.size();) width += codepointWidth(decode(text, pos));
  return width;
}

std::size_t nextGraphemeBoundary(std::string_view text, std::size_t pos) noexcept {
  if (pos >= text.size()) return text.size();
  ClusterState state(decode(text, pos));
  while (pos < text.size()) {
    std::size_t next = pos;
    const char32_t cp = decode(text, next);
    const GraphemeBreak current = graphemeBreakOf(cp);
    if (state.breaksBefore(cp, current)) return pos;
    state.advance(cp, current);
    pos = next;
  }
  return pos;
}

std::size_t graphemeCount(std::string_view text) noexcept {
  std::size_t count = 0;
  for (std::size_t pos = 0; pos < text.size(); pos = nextGraphemeBoundary(text, pos)) ++count;
  return count;
}

std::string_view version() noexcept { return unicodeVersion; }

}  // namespace turbotoot::unicode
