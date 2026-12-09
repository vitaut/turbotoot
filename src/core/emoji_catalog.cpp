#include "core/emoji_catalog.hpp"

#include <algorithm>
#include <optional>
#include <string>

#include "core/strings.hpp"

namespace turbotoot {
namespace {

std::optional<int> matchRank(const mastodon::CustomEmoji& emoji, std::string_view query) {
  const std::string shortcode = strings::toLower(emoji.shortcode);
  if (shortcode == query) return 0;
  if (shortcode.starts_with(query)) return 1;
  for (std::size_t pos = shortcode.find_first_of("_-"); pos != std::string::npos;
       pos = shortcode.find_first_of("_-", pos + 1))
    if (std::string_view(shortcode).substr(pos + 1).starts_with(query)) return 2;
  if (shortcode.find(query) != std::string::npos) return 3;
  if (strings::containsIgnoreCase(emoji.category, query)) return 4;
  return std::nullopt;
}

}  // namespace

EmojiCatalog::EmojiCatalog(std::vector<mastodon::CustomEmoji> emojis) : emojis_(std::move(emojis)) {
  std::erase_if(emojis_, [](const mastodon::CustomEmoji& e) { return !e.visibleInPicker; });
  std::stable_sort(emojis_.begin(), emojis_.end(), [](const auto& a, const auto& b) {
    const std::string ca = strings::toLower(a.category), cb = strings::toLower(b.category);
    if (ca != cb) return ca < cb;
    return strings::toLower(a.shortcode) < strings::toLower(b.shortcode);
  });
}

std::vector<std::size_t> EmojiCatalog::search(std::string_view query) const {
  query = strings::trim(query);
  while (!query.empty() && query.front() == ':') query.remove_prefix(1);
  while (!query.empty() && query.back() == ':') query.remove_suffix(1);
  const std::string needle = strings::toLower(query);

  std::vector<std::pair<int, std::size_t>> ranked;
  for (std::size_t i = 0; i < emojis_.size(); ++i)
    if (needle.empty())
      ranked.emplace_back(0, i);
    else if (auto rank = matchRank(emojis_[i], needle))
      ranked.emplace_back(*rank, i);
  std::stable_sort(ranked.begin(), ranked.end(),
                   [](const auto& a, const auto& b) { return a.first < b.first; });

  std::vector<std::size_t> result;
  result.reserve(ranked.size());
  for (const auto& [rank, index] : ranked) result.push_back(index);
  return result;
}

const mastodon::CustomEmoji* EmojiCatalog::find(std::string_view shortcode) const {
  const auto it = std::find_if(emojis_.begin(), emojis_.end(),
                               [&](const auto& e) { return e.shortcode == shortcode; });
  return it == emojis_.end() ? nullptr : &*it;
}

}  // namespace turbotoot
