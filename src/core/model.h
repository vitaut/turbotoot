#pragma once

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// Mastodon API entities, reduced to the fields turbotoot uses.
// See https://docs.joinmastodon.org/entities/.
namespace turbotoot::mastodon {

struct CustomEmoji {
  std::string shortcode;
  std::string url;
  std::string staticUrl;
  std::string category;
  bool visibleInPicker = true;
};

struct Account {
  std::string id;
  std::string username;
  std::string acct;  // "user" for local accounts, "user@domain" for remote ones.
  std::string displayName;
  std::string note;  // HTML.
  std::string url;
  std::string avatar;
  std::string avatarStatic;
  bool bot = false;
  bool locked = false;
  int followersCount = 0;
  int followingCount = 0;
  int statusesCount = 0;
  std::vector<CustomEmoji> emojis;
};

enum class Visibility { Public, Unlisted, Private, Direct };

// The name the API uses for `visibility`, e.g. "unlisted".
std::string_view apiName(Visibility visibility);
std::optional<Visibility> parseVisibility(std::string_view text);

struct MediaAttachment {
  std::string id;
  std::string type;  // image, gifv, video, audio or unknown.
  std::string url;
  std::string previewUrl;
  std::string description;
};

struct Mention {
  std::string id;
  std::string username;
  std::string acct;
  std::string url;
};

struct Tag {
  std::string name;
  std::string url;
};

struct PollOption {
  std::string title;
  std::optional<int> votesCount;  // Unknown until the poll ends for hidden-total polls.
};

struct Poll {
  std::string id;
  std::string expiresAt;
  bool expired = false;
  bool multiple = false;
  bool voted = false;
  int votesCount = 0;
  std::vector<PollOption> options;
  std::vector<int> ownVotes;
};

struct Status {
  std::string id;
  std::string uri;
  std::string url;
  std::string createdAt;
  Account account;
  std::string content;  // HTML.
  std::string spoilerText;
  Visibility visibility = Visibility::Public;
  bool sensitive = false;
  std::string language;
  std::string inReplyToId;
  std::string inReplyToAccountId;
  int repliesCount = 0;
  int reblogsCount = 0;
  int favouritesCount = 0;
  bool reblogged = false;
  bool favourited = false;
  bool bookmarked = false;
  std::vector<MediaAttachment> mediaAttachments;
  std::vector<Mention> mentions;
  std::vector<Tag> tags;
  std::vector<CustomEmoji> emojis;
  std::optional<Poll> poll;
  std::shared_ptr<const Status> reblog;  // Set if this status is a boost.

  // The status whose content is shown: the boosted one for boosts.
  const Status& shown() const { return reblog ? *reblog : *this; }
};

enum class NotificationType {
  Mention,
  Status,
  Reblog,
  Follow,
  FollowRequest,
  Favourite,
  Poll,
  Update,
  Other,
};

struct Notification {
  std::string id;
  NotificationType type = NotificationType::Other;
  std::string createdAt;
  Account account;
  std::optional<Status> status;
};

struct Instance {
  std::string domain;
  std::string title;
  std::string version;
  std::string description;
  int maxCharacters = 500;
  int charactersReservedPerUrl = 23;
};

struct SearchResults {
  std::vector<Account> accounts;
  std::vector<Status> statuses;
  std::vector<Tag> hashtags;
};

// Mastodon status ids are decimal numbers that may exceed 64 bits, so they are
// compared by length first. Returns true if `a` is older than `b`.
bool olderId(std::string_view a, std::string_view b) noexcept;

}  // namespace turbotoot::mastodon
