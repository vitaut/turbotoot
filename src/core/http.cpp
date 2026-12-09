#include "core/http.h"

#include <algorithm>
#include <charconv>

#include "core/strings.h"
#include "core/time_format.h"

namespace turbotoot::http {
namespace {

int hexValue(char c) {
  if (strings::isAsciiDigit(c)) return c - '0';
  const char lower = strings::toLower(c);
  if (lower >= 'a' && lower <= 'f') return lower - 'a' + 10;
  return -1;
}

std::size_t skipSpaces(std::string_view text, std::size_t pos) {
  while (pos < text.size() && (text[pos] == ' ' || text[pos] == '\t')) ++pos;
  return pos;
}

// Reads a Link header parameter value starting at `pos`, either a token or a
// quoted string, and moves `pos` past it.
std::string parameterValue(std::string_view header, std::size_t& pos) {
  std::string value;
  if (pos < header.size() && header[pos] == '"') {
    for (++pos; pos < header.size() && header[pos] != '"'; ++pos) {
      if (header[pos] == '\\' && pos + 1 < header.size()) ++pos;
      value += header[pos];
    }
    if (pos < header.size()) ++pos;
    return value;
  }
  const std::size_t end = std::min(header.find_first_of(";,", pos), header.size());
  value = strings::trim(header.substr(pos, end - pos));
  pos = end;
  return value;
}

bool hasRelation(std::string_view relations, std::string_view rel) {
  for (std::size_t pos = 0; pos < relations.size();) {
    const std::size_t end = std::min(relations.find(' ', pos), relations.size());
    if (strings::equalsIgnoreCase(relations.substr(pos, end - pos), rel)) return true;
    pos = end + 1;
  }
  return false;
}

}  // namespace

std::optional<std::string_view> Response::header(std::string_view name) const {
  for (const auto& [key, value] : headers)
    if (strings::equalsIgnoreCase(key, name)) return value;
  return std::nullopt;
}

std::string percentEncode(std::string_view text) {
  constexpr char digits[] = "0123456789ABCDEF";
  std::string result;
  result.reserve(text.size());
  for (const char c : text) {
    if (strings::isAsciiAlnum(c) || c == '-' || c == '.' || c == '_' || c == '~') {
      result += c;
    } else {
      const auto byte = static_cast<unsigned char>(c);
      result += '%';
      result += digits[byte >> 4];
      result += digits[byte & 0xF];
    }
  }
  return result;
}

std::string percentDecode(std::string_view text) {
  std::string result;
  result.reserve(text.size());
  for (std::size_t i = 0; i < text.size(); ++i) {
    if (text[i] == '%' && i + 2 < text.size()) {
      const int high = hexValue(text[i + 1]), low = hexValue(text[i + 2]);
      if (high >= 0 && low >= 0) {
        result += static_cast<char>(high * 16 + low);
        i += 2;
        continue;
      }
    }
    result += text[i];
  }
  return result;
}

std::string formEncode(const Parameters& params) {
  std::string result;
  for (const auto& [name, value] : params) {
    if (value.empty()) continue;
    if (!result.empty()) result += '&';
    result += percentEncode(name);
    result += '=';
    result += percentEncode(value);
  }
  return result;
}

std::string queryString(const Parameters& params) {
  std::string form = formEncode(params);
  return form.empty() ? form : "?" + form;
}

std::optional<std::string> queryParameter(std::string_view url, std::string_view name) {
  url = url.substr(0, url.find('#'));
  const std::size_t question = url.find('?');
  if (question == std::string_view::npos) return std::nullopt;
  std::string_view query = url.substr(question + 1);
  while (!query.empty()) {
    const std::size_t amp = std::min(query.find('&'), query.size());
    const std::string_view pair = query.substr(0, amp);
    const std::size_t equals = std::min(pair.find('='), pair.size());
    if (percentDecode(pair.substr(0, equals)) == name)
      return percentDecode(pair.substr(std::min(equals + 1, pair.size())));
    query.remove_prefix(std::min(amp + 1, query.size()));
  }
  return std::nullopt;
}

std::optional<std::string> linkTarget(std::string_view header, std::string_view rel) {
  std::size_t pos = 0;
  while (pos < header.size()) {
    const std::size_t open = header.find('<', pos);
    const std::size_t close = header.find('>', open);
    if (open == std::string_view::npos || close == std::string_view::npos) break;
    const std::string_view target = header.substr(open + 1, close - open - 1);
    bool matches = false;
    pos = close + 1;
    while (pos < header.size() && header[pos] != ',') {
      if (header[pos] != ';') {
        ++pos;
        continue;
      }
      pos = skipSpaces(header, pos + 1);
      const std::size_t nameEnd = std::min(header.find_first_of("=;,", pos), header.size());
      const std::string_view name = strings::trim(header.substr(pos, nameEnd - pos));
      pos = nameEnd;
      if (pos < header.size() && header[pos] == '=') {
        pos = skipSpaces(header, pos + 1);
        const std::string value = parameterValue(header, pos);
        if (strings::equalsIgnoreCase(name, "rel") && hasRelation(value, rel)) matches = true;
      }
    }
    if (matches) return std::string(target);
  }
  return std::nullopt;
}

std::optional<std::chrono::seconds> retryAfter(const Response& response,
                                               std::chrono::system_clock::time_point now) {
  using std::chrono::seconds;
  if (const auto value = response.header("Retry-After")) {
    const std::string_view text = strings::trim(*value);
    long long count = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), count);
    if (error == std::errc() && end == text.data() + text.size() && count >= 0)
      return std::max(seconds(1), seconds(count));
  }
  if (const auto value = response.header("X-RateLimit-Reset")) {
    if (const auto reset = timefmt::parse(strings::trim(*value))) {
      const auto wait = std::chrono::ceil<seconds>(*reset - now);
      return std::max(seconds(1), wait);
    }
  }
  return std::nullopt;
}

}  // namespace turbotoot::http
