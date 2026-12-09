#pragma once

#include <algorithm>
#include <string>
#include <string_view>

// Locale-independent ASCII helpers. Non-ASCII bytes pass through unchanged,
// which keeps UTF-8 intact.
namespace turbotoot::strings {

constexpr bool isAsciiAlpha(char c) noexcept {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

constexpr bool isAsciiDigit(char c) noexcept { return c >= '0' && c <= '9'; }

constexpr bool isAsciiAlnum(char c) noexcept { return isAsciiAlpha(c) || isAsciiDigit(c); }

constexpr bool isAsciiSpace(char c) noexcept {
  return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v';
}

constexpr char toLower(char c) noexcept { return c >= 'A' && c <= 'Z' ? char(c - 'A' + 'a') : c; }

inline std::string toLower(std::string_view text) {
  std::string result(text);
  std::transform(result.begin(), result.end(), result.begin(),
                 [](char c) { return toLower(c); });
  return result;
}

constexpr bool equalsIgnoreCase(std::string_view a, std::string_view b) noexcept {
  return std::equal(a.begin(), a.end(), b.begin(), b.end(),
                    [](char x, char y) { return toLower(x) == toLower(y); });
}

constexpr bool containsIgnoreCase(std::string_view haystack, std::string_view needle) noexcept {
  return std::search(haystack.begin(), haystack.end(), needle.begin(), needle.end(),
                     [](char x, char y) { return toLower(x) == toLower(y); }) != haystack.end();
}

constexpr std::string_view trim(std::string_view text) noexcept {
  while (!text.empty() && isAsciiSpace(text.front())) text.remove_prefix(1);
  while (!text.empty() && isAsciiSpace(text.back())) text.remove_suffix(1);
  return text;
}

}  // namespace turbotoot::strings
