#include "core/compose.hpp"

#include <algorithm>
#include <vector>

#include "core/strings.hpp"
#include "core/unicode.hpp"

namespace turbotoot::compose {
namespace {

using strings::isAsciiAlnum;

bool isWordChar(char c) { return isAsciiAlnum(c) || c == '_'; }

bool startsWithIgnoreCase(std::string_view text, std::size_t pos, std::string_view prefix) {
  return text.size() - pos >= prefix.size() &&
         strings::equalsIgnoreCase(text.substr(pos, prefix.size()), prefix);
}

// Returns the end of the URL starting at `pos`, if there is one. Like
// Mastodon, trailing punctuation and unbalanced closing parentheses are not
// considered part of the URL.
std::optional<std::size_t> matchUrl(std::string_view text, std::size_t pos) {
  std::size_t end = pos;
  if (startsWithIgnoreCase(text, pos, "https://"))
    end += 8;
  else if (startsWithIgnoreCase(text, pos, "http://"))
    end += 7;
  else
    return std::nullopt;
  const std::size_t hostBegin = end;
  int depth = 0;
  while (end < text.size() && !strings::isAsciiSpace(text[end])) {
    if (text[end] == '(') ++depth;
    if (text[end] == ')' && --depth < 0) break;
    ++end;
  }
  constexpr std::string_view trailing = ".,:;!?'\"";
  while (end > hostBegin && trailing.find(text[end - 1]) != std::string_view::npos) --end;
  if (end == hostBegin) return std::nullopt;
  return end;
}

struct RemoteMention {
  std::string_view username;
  std::size_t end;
};

// Matches @username@domain at `pos`.
std::optional<RemoteMention> matchRemoteMention(std::string_view text, std::size_t pos) {
  std::size_t i = pos + 1;
  while (i < text.size() && isWordChar(text[i])) ++i;
  if (i == pos + 1 || i >= text.size() || text[i] != '@') return std::nullopt;
  const std::string_view username = text.substr(pos + 1, i - pos - 1);
  std::size_t end = ++i;
  while (end < text.size() && (isAsciiAlnum(text[end]) || text[end] == '.' || text[end] == '-'))
    ++end;
  while (end > i && !isAsciiAlnum(text[end - 1])) --end;
  if (end - i < 2) return std::nullopt;
  return RemoteMention{username, end};
}

bool isHostLabel(std::string_view label) {
  return !label.empty() && label.size() <= 63 && label.front() != '-' && label.back() != '-' &&
         std::all_of(label.begin(), label.end(), [](char c) { return isAsciiAlnum(c) || c == '-'; });
}

}  // namespace

int countableLength(std::string_view text, int urlLength) {
  std::string countable;
  countable.reserve(text.size());
  for (std::size_t pos = 0; pos < text.size();) {
    const bool boundary = pos == 0 || (!isWordChar(text[pos - 1]) && text[pos - 1] != '/');
    if (boundary) {
      if (auto end = matchUrl(text, pos)) {
        countable.append(static_cast<std::size_t>(std::max(urlLength, 0)), 'x');
        pos = *end;
        continue;
      }
      if (text[pos] == '@') {
        if (auto mention = matchRemoteMention(text, pos)) {
          countable += '@';
          countable += mention->username;
          pos = mention->end;
          continue;
        }
      }
    }
    countable += text[pos++];
  }
  return static_cast<int>(unicode::graphemeCount(countable));
}

std::string shortcodeInsertion(std::string_view before, std::string_view shortcode,
                               std::string_view after) {
  // Non-ASCII neighbours are most likely letters, which also need separating.
  auto glued = [](char c) {
    return isAsciiAlnum(c) || c == ':' || c == '_' || static_cast<unsigned char>(c) >= 0x80;
  };
  std::string result;
  if (!before.empty() && glued(before.back())) result += ' ';
  result += ':';
  result += shortcode;
  result += ':';
  if (after.empty() || glued(after.front())) result += ' ';
  return result;
}

std::optional<std::string> normalizeInstance(std::string_view input) {
  std::string_view host = strings::trim(input);
  if (const std::size_t scheme = host.find("://"); scheme != std::string_view::npos) {
    const std::string_view name = host.substr(0, scheme);
    if (!strings::equalsIgnoreCase(name, "https") && !strings::equalsIgnoreCase(name, "http"))
      return std::nullopt;
    host.remove_prefix(scheme + 3);
  } else if (const std::size_t at = host.rfind('@'); at != std::string_view::npos) {
    host.remove_prefix(at + 1);
  }
  host = host.substr(0, host.find_first_of("/?#"));
  std::string_view port;
  if (const std::size_t colon = host.find(':'); colon != std::string_view::npos) {
    port = host.substr(colon + 1);
    host = host.substr(0, colon);
    if (port.empty() || port.size() > 5 ||
        !std::all_of(port.begin(), port.end(), strings::isAsciiDigit))
      return std::nullopt;
  }
  const std::string lower = strings::toLower(host);
  std::vector<std::string_view> labels;
  for (std::size_t pos = 0;;) {
    const std::size_t dot = std::min(lower.find('.', pos), lower.size());
    labels.push_back(std::string_view(lower).substr(pos, dot - pos));
    if (dot == lower.size()) break;
    pos = dot + 1;
  }
  const bool valid = std::all_of(labels.begin(), labels.end(), isHostLabel) &&
                     (labels.size() >= 2 || lower == "localhost");
  if (!valid) return std::nullopt;
  return port.empty() ? lower : lower + ":" + std::string(port);
}

}  // namespace turbotoot::compose
