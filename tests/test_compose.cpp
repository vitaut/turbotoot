#include "core/compose.hpp"

#include <doctest.h>

#include <string>

using namespace turbotoot::compose;

TEST_CASE("countableLength counts grapheme clusters") {
  CHECK(countableLength("") == 0);
  CHECK(countableLength("hello") == 5);
  CHECK(countableLength("h\u00E9llo w\u00F6rld") == 11);
  CHECK(countableLength("\U0001F44D\U0001F3FD") == 1);
  CHECK(countableLength("\U0001F468\u200D\U0001F469\u200D\U0001F467!") == 2);
  CHECK(countableLength(std::string(500, 'x')) == 500);
}

TEST_CASE("countableLength counts every URL as 23 characters") {
  CHECK(countableLength("check https://example.com/a/very/long/path/that/goes/on") == 6 + 23);
  CHECK(countableLength("http://x.io") == 23);
  CHECK(countableLength("see https://example.com.") == 4 + 23 + 1);
  CHECK(countableLength("(https://en.wikipedia.org/wiki/Pascal_(programming_language))") ==
        1 + 23 + 1);
  CHECK(countableLength("HTTPS://EXAMPLE.COM and more") == 23 + 9);
  CHECK(countableLength("nohttps://example.com") == 21);
  CHECK(countableLength("https://") == 8);
}

TEST_CASE("countableLength counts remote mentions without their domain") {
  CHECK(countableLength("@alice@example.social hi") == 9);
  CHECK(countableLength("@bob hi") == 7);
  CHECK(countableLength("cc @Pascal_Fan@retro.computer.") == 3 + 11 + 1);
  CHECK(countableLength("mail me@example.com") == 19);
}

TEST_CASE("shortcodeInsertion separates shortcodes from surrounding words") {
  CHECK(shortcodeInsertion("", "blobcat", "") == ":blobcat: ");
  CHECK(shortcodeInsertion(" ", "blobcat", "") == ":blobcat: ");
  CHECK(shortcodeInsertion("a", "blobcat", "") == " :blobcat: ");
  CHECK(shortcodeInsertion(":", "blobcat", "") == " :blobcat: ");
  CHECK(shortcodeInsertion("\n", "blobcat", " ") == ":blobcat:");
  CHECK(shortcodeInsertion("(", "blobcat", ")") == ":blobcat:");
  CHECK(shortcodeInsertion(" ", "blobcat", "x") == ":blobcat: ");
}

TEST_CASE("normalizeInstance extracts host names") {
  CHECK(normalizeInstance("mastodon.social") == "mastodon.social");
  CHECK(normalizeInstance("  https://Mastodon.Social/about  ") == "mastodon.social");
  CHECK(normalizeInstance("@Gargron@mastodon.social") == "mastodon.social");
  CHECK(normalizeInstance("http://localhost:3000/") == "localhost:3000");
  CHECK(normalizeInstance("xn--8ws00zhy3a.com") == "xn--8ws00zhy3a.com");
}

TEST_CASE("normalizeInstance rejects implausible input") {
  CHECK_FALSE(normalizeInstance(""));
  CHECK_FALSE(normalizeInstance("not a domain"));
  CHECK_FALSE(normalizeInstance("intranet"));
  CHECK_FALSE(normalizeInstance("exa_mple.com"));
  CHECK_FALSE(normalizeInstance("-bad.example"));
  CHECK_FALSE(normalizeInstance("double..dot.example"));
  CHECK_FALSE(normalizeInstance("example.com:port"));
  CHECK_FALSE(normalizeInstance("ftp://example.com"));
}
