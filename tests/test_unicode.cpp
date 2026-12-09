#include "core/unicode.hpp"

#include <doctest.h>

#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using namespace turbotoot::unicode;

TEST_CASE("decode handles every UTF-8 sequence length") {
  const std::string text = "A\u00E9\u20AC\U0001F600";
  std::size_t pos = 0;
  CHECK(decode(text, pos) == U'A');
  CHECK(pos == 1);
  CHECK(decode(text, pos) == U'\u00E9');
  CHECK(pos == 3);
  CHECK(decode(text, pos) == U'\u20AC');
  CHECK(pos == 6);
  CHECK(decode(text, pos) == U'\U0001F600');
  CHECK(pos == 10);
}

TEST_CASE("decode replaces malformed input one byte at a time") {
  for (std::string_view bad : {"\x80", "\xC3", "\xC0\xAF", "\xED\xA0\x80", "\xF4\x90\x80\x80",
                               "\xE2\x82"}) {
    CAPTURE(bad);
    std::size_t pos = 0;
    CHECK(decode(bad, pos) == replacementCharacter);
    CHECK(pos == 1);
  }
}

TEST_CASE("append encodes scalar values and replaces surrogates") {
  for (char32_t cp : {U'a', U'\u00DF', U'\u4E2D', U'\U0001F9A3'}) {
    std::string out;
    append(out, cp);
    std::size_t pos = 0;
    CHECK(decode(out, pos) == cp);
    CHECK(pos == out.size());
  }
  std::string surrogate;
  append(surrogate, 0xD800);
  CHECK(surrogate == "\uFFFD");
}

TEST_CASE("sanitize normalizes line breaks and drops control characters") {
  CHECK(sanitize("a\tb\r\nc\rd\x01"
                 "e\x7F") == "a b\nc\nde");
  CHECK(sanitize("line\u2028next") == "line\nnext");
  CHECK(sanitize("ok\xFF") == "ok\uFFFD");
}

TEST_CASE("code point widths follow wcwidth conventions") {
  CHECK(codepointWidth(U'A') == 1);
  CHECK(codepointWidth(U'\u2550') == 1);      // ═
  CHECK(codepointWidth(U'\u2194') == 1);      // ↔ (ambiguous width)
  CHECK(codepointWidth(U'\u00AD') == 1);      // soft hyphen is displayed
  CHECK(codepointWidth(U'\u0301') == 0);      // combining acute accent
  CHECK(codepointWidth(U'\u200D') == 0);      // zero width joiner
  CHECK(codepointWidth(U'\uFE0F') == 0);      // variation selector-16
  CHECK(codepointWidth(U'\u1160') == 0);      // Hangul jungseong filler
  CHECK(codepointWidth(U'\a') == 0);
  CHECK(codepointWidth(U'\u4E2D') == 2);      // 中
  CHECK(codepointWidth(U'\uAC00') == 2);      // 가
  CHECK(codepointWidth(U'\uFF21') == 2);      // fullwidth A
  CHECK(codepointWidth(U'\U0001F600') == 2);  // 😀
  CHECK(codepointWidth(U'\U0001F9A3') == 2);  // 🦣
}

TEST_CASE("displayWidth sums the widths of all code points") {
  CHECK(displayWidth("") == 0);
  CHECK(displayWidth("turbotoot") == 9);
  CHECK(displayWidth("\u65E5\u672C\u8A9E") == 6);  // 日本語
  CHECK(displayWidth("e\u0301") == 1);
  CHECK(displayWidth("\U0001F44D\U0001F3FD") == 4);  // Turbo Vision draws the modifier separately
}

TEST_CASE("grapheme clusters keep combining sequences together") {
  CHECK(graphemeCount("") == 0);
  CHECK(graphemeCount("abc") == 3);
  CHECK(graphemeCount("e\u0301") == 1);
  CHECK(graphemeCount("\r\n") == 1);
  CHECK(graphemeCount("\U0001F44D\U0001F3FD") == 1);
  CHECK(graphemeCount("\U0001F468\u200D\U0001F469\u200D\U0001F467") == 1);
  CHECK(graphemeCount("\U0001F1EF\U0001F1F5\U0001F1EB\U0001F1F7") == 2);  // 🇯🇵🇫🇷
  CHECK(graphemeCount("\u0915\u094D\u0937") == 1);                          // क्ष (GB9c)
}

TEST_CASE("grapheme boundaries match the Unicode conformance tests") {
  std::ifstream file(TURBOTOOT_TEST_DATA_DIR "/GraphemeBreakTest.txt");
  REQUIRE(file);
  int cases = 0;
  for (std::string line; std::getline(file, line);) {
    line.erase(std::min(line.find('#'), line.size()));
    std::istringstream tokens(line);
    std::string text;
    std::vector<std::size_t> expected;
    for (std::string token; tokens >> token;) {
      if (token == "\u00F7") {
        if (!text.empty()) expected.push_back(text.size());
      } else if (token != "\u00D7") {
        append(text, static_cast<char32_t>(std::stoul(token, nullptr, 16)));
      }
    }
    if (text.empty()) continue;
    std::vector<std::size_t> actual;
    for (std::size_t pos = 0; pos < text.size();) {
      pos = nextGraphemeBoundary(text, pos);
      actual.push_back(pos);
    }
    CAPTURE(line);
    CHECK(actual == expected);
    ++cases;
  }
  CHECK(cases > 700);
}
