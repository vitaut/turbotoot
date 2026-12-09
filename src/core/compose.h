#pragma once

#include <optional>
#include <string>
#include <string_view>

// Rules Mastodon applies to text the user types.
namespace turbotoot::compose {

// Number of characters every URL counts as, whatever its real length.
inline constexpr int defaultUrlLength = 23;

// Returns the length of `text` the way Mastodon counts it against the
// instance's character limit: in grapheme clusters, with every http(s) URL
// counting as `urlLength` characters and remote mentions (@user@domain)
// counting as just @user.
int countableLength(std::string_view text, int urlLength = defaultUrlLength);

// Returns the text to insert at the cursor so that `:shortcode:` is
// recognized as a custom emoji: Mastodon requires emoji shortcodes not to be
// glued to letters, digits or colons. `before` and `after` are the characters
// surrounding the cursor (empty at the start/end of the text).
std::string shortcodeInsertion(std::string_view before, std::string_view shortcode,
                               std::string_view after);

// Extracts the instance domain from user input such as "mastodon.social",
// "https://Mastodon.Social/about" or "@user@mastodon.social". Returns
// std::nullopt if the input is not a plausible host name (with optional port).
std::optional<std::string> normalizeInstance(std::string_view input);

}  // namespace turbotoot::compose
