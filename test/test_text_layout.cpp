#include "core/text_layout.h"

#include <doctest.h>

#include <string>
#include <vector>

using namespace turbotoot::text;
using Lines = std::vector<std::string>;

TEST_CASE("wrap keeps short text on one line") {
  CHECK(wrapToStrings("hello world", 20) == Lines{"hello world"});
  CHECK(wrapToStrings("hello world", 11) == Lines{"hello world"});
}

TEST_CASE("wrap breaks at spaces and drops them") {
  CHECK(wrapToStrings("hello world", 5) == Lines{"hello", "world"});
  CHECK(wrapToStrings("hello world", 8) == Lines{"hello", "world"});
  CHECK(wrapToStrings("aaaa bbbb cccc", 9) == Lines{"aaaa bbbb", "cccc"});
  CHECK(wrapToStrings("a   b", 2) == Lines{"a", "b"});
  CHECK(wrapToStrings("trailing   ", 8) == Lines{"trailing"});
}

TEST_CASE("wrap preserves hard line breaks and indentation") {
  CHECK(wrapToStrings("", 10) == Lines{""});
  CHECK(wrapToStrings("a\nb", 10) == Lines{"a", "b"});
  CHECK(wrapToStrings("a\n\nb", 10) == Lines{"a", "", "b"});
  CHECK(wrapToStrings("  indented line", 20) == Lines{"  indented line"});
}

TEST_CASE("wrap splits words that are longer than a line") {
  CHECK(wrapToStrings("abcdefghij", 4) == Lines{"abcd", "efgh", "ij"});
  CHECK(wrapToStrings("a bbbbbbbbbbbb", 5) == Lines{"a", "bbbbb", "bbbbb", "bb"});
}

TEST_CASE("wrap prefers breaks after hyphens and slashes") {
  CHECK(wrapToStrings("well-known", 6) == Lines{"well-", "known"});
  CHECK(wrapToStrings("https://example.com/a/b", 12) == Lines{"https://", "example.com/", "a/b"});
}

TEST_CASE("wrap measures display width, not bytes") {
  // Every ideograph is two columns wide and may be broken anywhere.
  CHECK(wrapToStrings("\u65E5\u672C\u8A9E\u306E\u30C6\u30AD\u30B9\u30C8", 6) ==
        Lines{"\u65E5\u672C\u8A9E", "\u306E\u30C6\u30AD", "\u30B9\u30C8"});
  CHECK(wrapToStrings("hi \u65E5\u672C", 5) == Lines{"hi \u65E5", "\u672C"});
  CHECK(wrapToStrings("a\u65E5", 2) == Lines{"a", "\u65E5"});
  CHECK(wrapToStrings("\u65E5", 1) == Lines{"\u65E5"});
  CHECK(wrapToStrings("caf\u00E9 cr\u00E8me br\u00FBl\u00E9e", 11) ==
        Lines{"caf\u00E9 cr\u00E8me", "br\u00FBl\u00E9e"});
}

TEST_CASE("wrap never splits grapheme clusters") {
  CHECK(wrapToStrings("e\u0301e\u0301e\u0301", 2) == Lines{"e\u0301e\u0301", "e\u0301"});
  CHECK(wrapToStrings("\U0001F44D\U0001F3FD\U0001F44D", 2) ==
        Lines{"\U0001F44D\U0001F3FD", "\U0001F44D"});
}

TEST_CASE("wrap returns byte ranges into the original text") {
  const std::string text = "one two\nthree";
  const auto lines = wrap(text, 5);
  REQUIRE(lines.size() == 3);
  CHECK(lines[0] == LineSpan{0, 3});
  CHECK(lines[1] == LineSpan{4, 7});
  CHECK(lines[2] == LineSpan{8, 13});
}

TEST_CASE("prefixFitting stops at grapheme boundaries") {
  CHECK(prefixFitting("hello", 3) == 3);
  CHECK(prefixFitting("hello", 10) == 5);
  CHECK(prefixFitting("\u65E5\u672C", 3) == 3);
  CHECK(prefixFitting("e\u0301x", 1) == 3);
  CHECK(prefixFitting("abc", 0) == 0);
}

TEST_CASE("truncate appends an ellipsis only when text is cut") {
  // Not POSIX truncate() from <unistd.h>, which glibc declares globally.
  using turbotoot::text::truncate;
  CHECK(truncate("hello", 5) == "hello");
  CHECK(truncate("hello world", 8) == "hello w\u2026");
  CHECK(truncate("\u65E5\u672C\u8A9E", 5) == "\u65E5\u672C\u2026");
  CHECK(truncate("abc", 0) == "");
  CHECK(truncate("abc", 1) == "\u2026");
}
