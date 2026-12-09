#include "core/html.hpp"

#include <doctest.h>

#include <string>

using namespace turbotoot::html;

namespace {

std::string styledText(const RichText& rich, std::size_t index) {
  const StyledRange& range = rich.styles.at(index);
  return rich.text.substr(range.begin, range.end - range.begin);
}

}  // namespace

TEST_CASE("paragraphs are separated by blank lines and <br> breaks lines") {
  CHECK(toPlainText("<p>Hello</p><p>World</p>") == "Hello\n\nWorld");
  CHECK(toPlainText("<p>line one<br />line two</p><p>next</p>") == "line one\nline two\n\nnext");
  CHECK(toPlainText("<p>a<br></p><p>b</p>") == "a\n\nb");
  CHECK(toPlainText("<p>a<br><br>b</p>") == "a\n\nb");
  CHECK(toPlainText("<br><p>  </p><p>text</p><br>") == "text");
}

TEST_CASE("whitespace is collapsed like a browser does") {
  CHECK(toPlainText("<p>  lots   of\n   space  </p>") == "lots of space");
  CHECK(toPlainText("one <b>two</b> three") == "one two three");
  CHECK(toPlainText("tab\there") == "tab here");
}

TEST_CASE("character references are decoded") {
  CHECK(toPlainText("<p>Tom &amp; Jerry &lt;3 &quot;cheese&quot; &#39;n&#x27; &apos;</p>") ==
        "Tom & Jerry <3 \"cheese\" 'n' '");
  CHECK(toPlainText("&#x1F418; &#128024;") == "\U0001F418 \U0001F418");
  CHECK(toPlainText("caf&eacute; &hellip; &mdash;") == "caf\u00E9 \u2026 \u2014");
  CHECK(decodeEntities("&bogus; &#xZZ; & &#;") == "&bogus; &#xZZ; & &#;");
  CHECK(decodeEntities("&#0; &#x110000;") == "\uFFFD \uFFFD");
}

TEST_CASE("mentions, hashtags and links become styled ranges") {
  const RichText rich = toRichText(
      R"(<p><span class="h-card" translate="no"><a href="https://mastodon.social/@Gargron" )"
      R"(class="u-url mention">@<span>Gargron</span></a></span> loves )"
      R"(<a href="https://mastodon.social/tags/retro" class="mention hashtag" rel="tag">)"
      R"(#<span>retro</span></a> and <a href="https://example.com/">example</a></p>)");
  CHECK(rich.text == "@Gargron loves #retro and example");
  REQUIRE(rich.styles.size() == 3);
  CHECK(rich.styles[0].style == Style::Mention);
  CHECK(styledText(rich, 0) == "@Gargron");
  CHECK(rich.styles[1].style == Style::Hashtag);
  CHECK(styledText(rich, 1) == "#retro");
  CHECK(rich.styles[2].style == Style::Link);
  CHECK(styledText(rich, 2) == "example");
  REQUIRE(rich.links.size() == 3);
  CHECK(rich.links[0].href == "https://mastodon.social/@Gargron");
  CHECK(rich.links[1].kind == Style::Hashtag);
  CHECK(rich.links[2].href == "https://example.com/");
}

TEST_CASE("invisible URL parts are hidden and shortened ones get an ellipsis") {
  const RichText rich = toRichText(
      R"(<p>see <a href="https://example.com/very/long/path" rel="nofollow noopener">)"
      R"(<span class="invisible">https://</span><span class="ellipsis">example.com/very/lo</span>)"
      R"(<span class="invisible">ng/path</span></a> now</p>)");
  CHECK(rich.text == "see example.com/very/lo\u2026 now");
  REQUIRE(rich.links.size() == 1);
  CHECK(rich.links[0].href == "https://example.com/very/long/path");
  CHECK(rich.text.substr(rich.links[0].begin, rich.links[0].end - rich.links[0].begin) ==
        "example.com/very/lo\u2026");
}

TEST_CASE("emphasis and code are styled") {
  const RichText rich = toRichText("<p>a <strong>bold</strong> <code>x++</code></p>");
  CHECK(rich.text == "a bold x++");
  REQUIRE(rich.styles.size() == 2);
  CHECK(rich.styles[0] == StyledRange{2, 6, Style::Emphasis});
  CHECK(rich.styles[1] == StyledRange{7, 10, Style::Code});
}

TEST_CASE("lists, quotes and preformatted text keep their structure") {
  CHECK(toPlainText("<p>Todo:</p><ul><li>one</li><li>two</li></ul><p>done</p>") ==
        "Todo:\n\n\u2022 one\n\u2022 two\n\ndone");
  CHECK(toPlainText("<ol><li>first</li><li>second</li></ol>") == "1. first\n2. second");
  CHECK(toPlainText("<ul><li>outer<ul><li>inner</li></ul></li></ul>") ==
        "\u2022 outer\n  \u2022 inner");
  CHECK(toPlainText("<p>said:</p><blockquote><p>hello<br>there</p></blockquote>") ==
        "said:\n\n> hello\n> there");
  CHECK(toPlainText("<pre>int  main()\n{\n}</pre>") == "int  main()\n{\n}");
}

TEST_CASE("unknown, unsafe and malformed markup degrades gracefully") {
  CHECK(toPlainText("<p>hi<script>alert(1)</script> there<style>p{}</style></p>") == "hi there");
  CHECK(toPlainText("<p>unclosed <em>tags") == "unclosed tags");
  CHECK(toPlainText("a < b and c > d") == "a < b and c > d");
  CHECK(toPlainText("dangling <a href=") == "dangling <a href=");
  CHECK(toPlainText("<!-- note -->visible") == "visible");
  CHECK(toPlainText("<p>bad\x01\xFF bytes</p>") == "bad\uFFFD bytes");
  CHECK(toPlainText("<img src=\"x.png\" alt=\":blobcat:\"> hi") == ":blobcat: hi");
}

TEST_CASE("escape protects markup characters") {
  CHECK(escape("<a href=\"x\">Tom & 'Jerry'</a>") ==
        "&lt;a href=&quot;x&quot;&gt;Tom &amp; &#39;Jerry&#39;&lt;/a&gt;");
}
