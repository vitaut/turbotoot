#include "core/html.hpp"

#include <fmt/format.h>

#include <algorithm>
#include <optional>

#include "core/strings.hpp"
#include "core/unicode.hpp"

namespace turbotoot::html {
namespace {

constexpr std::size_t npos = std::string_view::npos;

struct NamedEntity {
  std::string_view name;
  std::string_view value;
};

// Mastodon itself only produces the first five, the rest cover common output
// of other fediverse software.
constexpr NamedEntity namedEntities[] = {
    {"amp", "&"},          {"lt", "<"},           {"gt", ">"},           {"quot", "\""},
    {"apos", "'"},         {"nbsp", "\u00A0"},    {"hellip", "\u2026"},  {"mdash", "\u2014"},
    {"ndash", "\u2013"},   {"lsquo", "\u2018"},   {"rsquo", "\u2019"},   {"ldquo", "\u201C"},
    {"rdquo", "\u201D"},   {"laquo", "\u00AB"},   {"raquo", "\u00BB"},   {"bull", "\u2022"},
    {"middot", "\u00B7"},  {"copy", "\u00A9"},    {"reg", "\u00AE"},     {"trade", "\u2122"},
    {"deg", "\u00B0"},     {"times", "\u00D7"},   {"divide", "\u00F7"},  {"plusmn", "\u00B1"},
    {"euro", "\u20AC"},    {"pound", "\u00A3"},   {"yen", "\u00A5"},     {"cent", "\u00A2"},
    {"sect", "\u00A7"},    {"para", "\u00B6"},    {"iexcl", "\u00A1"},   {"iquest", "\u00BF"},
    {"aacute", "\u00E1"},  {"agrave", "\u00E0"},  {"acirc", "\u00E2"},   {"auml", "\u00E4"},
    {"aring", "\u00E5"},   {"eacute", "\u00E9"},  {"egrave", "\u00E8"},  {"ecirc", "\u00EA"},
    {"euml", "\u00EB"},    {"iacute", "\u00ED"},  {"igrave", "\u00EC"},  {"icirc", "\u00EE"},
    {"iuml", "\u00EF"},    {"oacute", "\u00F3"},  {"ograve", "\u00F2"},  {"ocirc", "\u00F4"},
    {"ouml", "\u00F6"},    {"uacute", "\u00FA"},  {"ugrave", "\u00F9"},  {"ucirc", "\u00FB"},
    {"uuml", "\u00FC"},    {"ccedil", "\u00E7"},  {"ntilde", "\u00F1"},  {"szlig", "\u00DF"},
    {"Auml", "\u00C4"},    {"Ouml", "\u00D6"},    {"Uuml", "\u00DC"},    {"Eacute", "\u00C9"},
};

std::optional<std::string> decodeReference(std::string_view reference) {
  if (reference.size() >= 2 && reference[0] == '#') {
    const bool hex = reference[1] == 'x' || reference[1] == 'X';
    const std::string_view digits = reference.substr(hex ? 2 : 1);
    if (digits.empty() || digits.size() > 8) return std::nullopt;
    std::uint32_t value = 0;
    for (char c : digits) {
      int digit = -1;
      if (strings::isAsciiDigit(c))
        digit = c - '0';
      else if (hex && strings::toLower(c) >= 'a' && strings::toLower(c) <= 'f')
        digit = strings::toLower(c) - 'a' + 10;
      if (digit < 0) return std::nullopt;
      value = value * (hex ? 16 : 10) + static_cast<std::uint32_t>(digit);
    }
    std::string result;
    unicode::append(result, value == 0 ? unicode::replacementCharacter : char32_t(value));
    return result;
  }
  for (const NamedEntity& entity : namedEntities)
    if (entity.name == reference) return std::string(entity.value);
  return std::nullopt;
}

// Returns the value of attribute `name` in the attribute part of a tag.
std::optional<std::string> attribute(std::string_view attributes, std::string_view name) {
  std::size_t pos = 0;
  auto skipSpaces = [&] {
    while (pos < attributes.size() && strings::isAsciiSpace(attributes[pos])) ++pos;
  };
  while (pos < attributes.size()) {
    skipSpaces();
    const std::size_t nameBegin = pos;
    while (pos < attributes.size() && !strings::isAsciiSpace(attributes[pos]) &&
           attributes[pos] != '=' && attributes[pos] != '/')
      ++pos;
    const std::string_view attributeName = attributes.substr(nameBegin, pos - nameBegin);
    if (attributeName.empty()) {
      ++pos;
      continue;
    }
    skipSpaces();
    std::string_view value;
    if (pos < attributes.size() && attributes[pos] == '=') {
      ++pos;
      skipSpaces();
      if (pos < attributes.size() && (attributes[pos] == '"' || attributes[pos] == '\'')) {
        const char quote = attributes[pos++];
        const std::size_t end = std::min(attributes.find(quote, pos), attributes.size());
        value = attributes.substr(pos, end - pos);
        pos = end + 1;
      } else {
        const std::size_t begin = pos;
        while (pos < attributes.size() && !strings::isAsciiSpace(attributes[pos])) ++pos;
        value = attributes.substr(begin, pos - begin);
      }
    }
    if (strings::equalsIgnoreCase(attributeName, name)) return decodeEntities(value);
  }
  return std::nullopt;
}

bool hasClass(std::string_view classes, std::string_view name) {
  std::size_t pos = 0;
  while (pos < classes.size()) {
    const std::size_t end = std::min(classes.find(' ', pos), classes.size());
    if (classes.substr(pos, end - pos) == name) return true;
    pos = end + 1;
  }
  return false;
}

bool isHeading(std::string_view name) {
  return name.size() == 2 && name[0] == 'h' && name[1] >= '1' && name[1] <= '6';
}

class Converter {
 public:
  RichText convert(std::string_view html) {
    const std::string input = unicode::sanitize(html);
    const std::string_view in = input;
    std::size_t pos = 0;
    while (pos < in.size()) {
      const std::size_t open = in.find('<', pos);
      text(in.substr(pos, std::min(open, in.size()) - pos));
      if (open == npos) break;
      if (in.compare(open, 4, "<!--") == 0) {
        const std::size_t close = in.find("-->", open + 4);
        pos = close == npos ? in.size() : close + 3;
        continue;
      }
      const bool tagLike = open + 1 < in.size() && (strings::isAsciiAlpha(in[open + 1]) ||
                                                    in[open + 1] == '/' || in[open + 1] == '!');
      const std::size_t close = tagLike ? in.find('>', open + 1) : npos;
      if (close == npos) {
        text(in.substr(open, 1));
        pos = open + 1;
        continue;
      }
      tag(in.substr(open + 1, close - open - 1));
      pos = close + 1;
    }
    endLink();
    while (!out_.text.empty() && out_.text.back() == ' ') out_.text.pop_back();
    for (StyledRange& range : out_.styles) range.end = std::min(range.end, out_.text.size());
    std::erase_if(out_.styles, [](const StyledRange& r) { return r.begin >= r.end; });
    return std::move(out_);
  }

 private:
  enum class Span { Plain, Invisible, Ellipsis };

  struct OpenLink {
    std::string href;
    Style kind;
    std::size_t begin = npos;  // Set when the first character of the link text is output.
  };

  struct List {
    bool ordered;
    int items = 0;
  };

  void tag(std::string_view raw) {
    const bool closing = !raw.empty() && raw[0] == '/';
    if (closing) raw.remove_prefix(1);
    std::size_t nameEnd = 0;
    while (nameEnd < raw.size() && strings::isAsciiAlnum(raw[nameEnd])) ++nameEnd;
    const std::string name = strings::toLower(raw.substr(0, nameEnd));
    if (name.empty()) return;
    if (closing)
      closeTag(name);
    else
      openTag(name, raw.substr(nameEnd));
  }

  void openTag(std::string_view name, std::string_view attributes) {
    if (name == "br") {
      ++pendingNewlines_;
      pendingSpace_ = false;
    } else if (name == "p" || isHeading(name)) {
      block(2);
    } else if (name == "div") {
      block(1);
    } else if (name == "pre") {
      block(2);
      ++pre_;
    } else if (name == "blockquote") {
      block(2);
      ++quotes_;
    } else if (name == "ul" || name == "ol") {
      block(lists_.empty() ? 2 : 1);
      lists_.push_back({name == "ol"});
    } else if (name == "li") {
      block(1);
      const std::string indent(lists_.empty() ? 0 : 2 * (lists_.size() - 1), ' ');
      if (!lists_.empty() && lists_.back().ordered)
        itemPrefix_ = fmt::format("{}{}. ", indent, ++lists_.back().items);
      else
        itemPrefix_ = indent + "\u2022 ";
    } else if (name == "a") {
      endLink();
      const std::string classes = attribute(attributes, "class").value_or("");
      Style kind = Style::Link;
      if (hasClass(classes, "hashtag"))
        kind = Style::Hashtag;
      else if (hasClass(classes, "mention"))
        kind = Style::Mention;
      link_ = OpenLink{attribute(attributes, "href").value_or(""), kind};
    } else if (name == "span") {
      const std::string classes = attribute(attributes, "class").value_or("");
      if (hasClass(classes, "invisible")) {
        spans_.push_back(Span::Invisible);
        ++invisible_;
      } else {
        spans_.push_back(hasClass(classes, "ellipsis") ? Span::Ellipsis : Span::Plain);
      }
    } else if (name == "strong" || name == "b" || name == "em" || name == "i") {
      ++emphasis_;
    } else if (name == "code") {
      ++code_;
    } else if (name == "img") {
      if (auto alt = attribute(attributes, "alt")) emit(*alt);
    } else if (name == "script" || name == "style") {
      ++skipped_;
    }
  }

  void closeTag(std::string_view name) {
    auto leave = [](int& depth) { depth = std::max(depth - 1, 0); };
    if (name == "p" || isHeading(name)) {
      block(2);
    } else if (name == "div" || name == "li") {
      block(1);
    } else if (name == "pre") {
      block(2);
      leave(pre_);
    } else if (name == "blockquote") {
      block(2);
      leave(quotes_);
    } else if (name == "ul" || name == "ol") {
      if (!lists_.empty()) lists_.pop_back();
      block(lists_.empty() ? 2 : 1);
    } else if (name == "a") {
      endLink();
    } else if (name == "span") {
      if (spans_.empty()) return;
      const Span span = spans_.back();
      spans_.pop_back();
      if (span == Span::Invisible) leave(invisible_);
      if (span == Span::Ellipsis) emit("\u2026");
    } else if (name == "strong" || name == "b" || name == "em" || name == "i") {
      leave(emphasis_);
    } else if (name == "code") {
      leave(code_);
    } else if (name == "script" || name == "style") {
      leave(skipped_);
    }
  }

  void block(int newlines) {
    if (!out_.text.empty()) pendingNewlines_ = std::max(pendingNewlines_, newlines);
    pendingSpace_ = false;
  }

  void endLink() {
    if (link_ && link_->begin != npos && out_.text.size() > link_->begin)
      out_.links.push_back({std::move(link_->href), link_->kind, link_->begin, out_.text.size()});
    link_.reset();
  }

  void text(std::string_view raw) {
    if (!raw.empty() && skipped_ == 0) emit(decodeEntities(raw));
  }

  void emit(std::string_view decoded) {
    if (invisible_ > 0) return;
    for (std::size_t pos = 0; pos < decoded.size();) {
      const std::size_t start = pos;
      const char32_t cp = unicode::decode(decoded, pos);
      if (pre_ > 0 && cp == U'\n') {
        ++pendingNewlines_;
      } else if (pre_ == 0 && (cp == U' ' || cp == U'\n')) {
        if (!atLineStart_) {
          pendingSpace_ = true;
          pendingSpaceStyle_ = currentStyle();
        }
      } else {
        put(decoded.substr(start, pos - start));
      }
    }
  }

  void put(std::string_view chunk) {
    if (pendingNewlines_ > 0) {
      if (!out_.text.empty()) {
        out_.text.append(static_cast<std::size_t>(pendingNewlines_), '\n');
        atLineStart_ = true;
      }
      pendingNewlines_ = 0;
      pendingSpace_ = false;
    }
    if (atLineStart_) {
      for (int i = 0; i < quotes_; ++i) append("> ", std::nullopt);
      append(itemPrefix_, std::nullopt);
      itemPrefix_.clear();
      pendingSpace_ = false;
    }
    if (pendingSpace_) append(" ", pendingSpaceStyle_);
    pendingSpace_ = false;
    if (link_ && link_->begin == npos) link_->begin = out_.text.size();
    append(chunk, currentStyle());
    atLineStart_ = false;
  }

  void append(std::string_view chunk, std::optional<Style> style) {
    if (chunk.empty()) return;
    const std::size_t begin = out_.text.size();
    out_.text += chunk;
    if (!style) return;
    if (!out_.styles.empty() && out_.styles.back().end == begin && out_.styles.back().style == *style)
      out_.styles.back().end = out_.text.size();
    else
      out_.styles.push_back({begin, out_.text.size(), *style});
  }

  std::optional<Style> currentStyle() const {
    if (link_) return link_->kind;
    if (code_ > 0) return Style::Code;
    if (emphasis_ > 0) return Style::Emphasis;
    return std::nullopt;
  }

  RichText out_;
  int pendingNewlines_ = 0;
  bool pendingSpace_ = false;
  std::optional<Style> pendingSpaceStyle_;
  bool atLineStart_ = true;
  std::string itemPrefix_;
  int pre_ = 0, quotes_ = 0, invisible_ = 0, emphasis_ = 0, code_ = 0, skipped_ = 0;
  std::optional<OpenLink> link_;
  std::vector<Span> spans_;
  std::vector<List> lists_;
};

}  // namespace

RichText toRichText(std::string_view html) { return Converter().convert(html); }

std::string toPlainText(std::string_view html) { return toRichText(html).text; }

std::string decodeEntities(std::string_view text) {
  std::string out;
  out.reserve(text.size());
  std::size_t pos = 0;
  while (pos < text.size()) {
    const std::size_t amp = text.find('&', pos);
    out.append(text.substr(pos, std::min(amp, text.size()) - pos));
    if (amp == npos) break;
    const std::size_t semicolon = text.find(';', amp + 1);
    if (semicolon != npos && semicolon - amp <= 32) {
      if (auto decoded = decodeReference(text.substr(amp + 1, semicolon - amp - 1))) {
        out += *decoded;
        pos = semicolon + 1;
        continue;
      }
    }
    out.push_back('&');
    pos = amp + 1;
  }
  return out;
}

std::string escape(std::string_view text) {
  std::string out;
  out.reserve(text.size());
  for (char c : text) {
    switch (c) {
      case '&': out += "&amp;"; break;
      case '<': out += "&lt;"; break;
      case '>': out += "&gt;"; break;
      case '"': out += "&quot;"; break;
      case '\'': out += "&#39;"; break;
      default: out.push_back(c);
    }
  }
  return out;
}

}  // namespace turbotoot::html
