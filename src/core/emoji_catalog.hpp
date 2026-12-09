#pragma once

#include <cstddef>
#include <span>
#include <string_view>
#include <vector>

#include "core/model.hpp"

namespace turbotoot {

// The custom emojis of an instance as shown in the emoji picker.
class EmojiCatalog {
 public:
  EmojiCatalog() = default;
  // Keeps the emojis that are visible in the picker, ordered by category and
  // then by shortcode (ignoring case).
  explicit EmojiCatalog(std::vector<mastodon::CustomEmoji> emojis);

  std::size_t size() const noexcept { return emojis_.size(); }
  bool empty() const noexcept { return emojis_.empty(); }
  const mastodon::CustomEmoji& operator[](std::size_t index) const { return emojis_[index]; }
  std::span<const mastodon::CustomEmoji> all() const noexcept { return emojis_; }

  // Returns the indices of the emojis matching `query`, best matches first:
  // exact shortcode, shortcode prefix, prefix of a word inside the shortcode
  // (after '_' or '-'), any substring and finally category name matches.
  // Matching ignores case and surrounding colons; an empty query matches all.
  std::vector<std::size_t> search(std::string_view query) const;

  // Returns the emoji with exactly this shortcode, or null.
  const mastodon::CustomEmoji* find(std::string_view shortcode) const;

 private:
  std::vector<mastodon::CustomEmoji> emojis_;
};

}  // namespace turbotoot
