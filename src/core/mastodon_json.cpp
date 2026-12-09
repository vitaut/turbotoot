#include "core/mastodon_json.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <climits>

#include "core/error.hpp"
#include "core/unicode.hpp"

namespace turbotoot::mastodon {
namespace {

using nlohmann::json;

const json* member(const json& object, std::string_view key) {
  const auto it = object.find(key);
  return it == object.end() || it->is_null() ? nullptr : &*it;
}

const json* objectMember(const json& object, std::string_view key) {
  const json* value = member(object, key);
  return value && value->is_object() ? value : nullptr;
}

std::string text(const json& object, std::string_view key) {
  const json* value = member(object, key);
  if (!value || !value->is_string()) return {};
  return unicode::sanitize(value->get_ref<const std::string&>());
}

// Ids are strings in Mastodon but plain numbers in some other servers.
std::string identifier(const json& object, std::string_view key) {
  const json* value = member(object, key);
  if (value && value->is_number_integer()) return value->dump();
  return text(object, key);
}

int integer(const json& object, std::string_view key) {
  const json* value = member(object, key);
  if (!value || !value->is_number()) return 0;
  return static_cast<int>(std::clamp(value->get<double>(), double(INT_MIN), double(INT_MAX)));
}

bool flag(const json& object, std::string_view key) {
  const json* value = member(object, key);
  return value && value->is_boolean() && value->get<bool>();
}

template <typename Parse>
auto list(const json& object, std::string_view key, Parse parse) {
  std::vector<decltype(parse(object))> result;
  if (const json* array = member(object, key); array && array->is_array())
    for (const json& element : *array)
      if (element.is_object()) result.push_back(parse(element));
  return result;
}

CustomEmoji emojiFrom(const json& j) {
  CustomEmoji emoji;
  emoji.shortcode = text(j, "shortcode");
  emoji.url = text(j, "url");
  emoji.staticUrl = text(j, "static_url");
  emoji.category = text(j, "category");
  const json* visible = member(j, "visible_in_picker");
  emoji.visibleInPicker = !visible || !visible->is_boolean() || visible->get<bool>();
  return emoji;
}

Account accountFrom(const json& j) {
  Account account;
  account.id = identifier(j, "id");
  account.username = text(j, "username");
  account.acct = text(j, "acct");
  account.displayName = text(j, "display_name");
  account.note = text(j, "note");
  account.url = text(j, "url");
  account.avatar = text(j, "avatar");
  account.avatarStatic = text(j, "avatar_static");
  account.bot = flag(j, "bot");
  account.locked = flag(j, "locked");
  account.followersCount = integer(j, "followers_count");
  account.followingCount = integer(j, "following_count");
  account.statusesCount = integer(j, "statuses_count");
  account.emojis = list(j, "emojis", emojiFrom);
  return account;
}

MediaAttachment mediaFrom(const json& j) {
  return {identifier(j, "id"), text(j, "type"), text(j, "url"), text(j, "preview_url"),
          text(j, "description")};
}

Mention mentionFrom(const json& j) {
  return {identifier(j, "id"), text(j, "username"), text(j, "acct"), text(j, "url")};
}

Tag tagFrom(const json& j) { return {text(j, "name"), text(j, "url")}; }

Poll pollFrom(const json& j) {
  Poll poll;
  poll.id = identifier(j, "id");
  poll.expiresAt = text(j, "expires_at");
  poll.expired = flag(j, "expired");
  poll.multiple = flag(j, "multiple");
  poll.voted = flag(j, "voted");
  poll.votesCount = integer(j, "votes_count");
  poll.options = list(j, "options", [](const json& option) {
    PollOption result{text(option, "title"), std::nullopt};
    if (const json* votes = member(option, "votes_count"); votes && votes->is_number())
      result.votesCount = integer(option, "votes_count");
    return result;
  });
  if (const json* votes = member(j, "own_votes"); votes && votes->is_array())
    for (const json& vote : *votes)
      if (vote.is_number_integer()) poll.ownVotes.push_back(vote.get<int>());
  return poll;
}

Status statusFrom(const json& j, bool allowReblog = true) {
  Status status;
  status.id = identifier(j, "id");
  status.uri = text(j, "uri");
  status.url = text(j, "url");
  status.createdAt = text(j, "created_at");
  if (const json* account = objectMember(j, "account")) status.account = accountFrom(*account);
  status.content = text(j, "content");
  status.spoilerText = text(j, "spoiler_text");
  status.visibility = parseVisibility(text(j, "visibility")).value_or(Visibility::Public);
  status.sensitive = flag(j, "sensitive");
  status.language = text(j, "language");
  status.inReplyToId = identifier(j, "in_reply_to_id");
  status.inReplyToAccountId = identifier(j, "in_reply_to_account_id");
  status.repliesCount = integer(j, "replies_count");
  status.reblogsCount = integer(j, "reblogs_count");
  status.favouritesCount = integer(j, "favourites_count");
  status.reblogged = flag(j, "reblogged");
  status.favourited = flag(j, "favourited");
  status.bookmarked = flag(j, "bookmarked");
  status.mediaAttachments = list(j, "media_attachments", mediaFrom);
  status.mentions = list(j, "mentions", mentionFrom);
  status.tags = list(j, "tags", tagFrom);
  status.emojis = list(j, "emojis", emojiFrom);
  if (const json* poll = objectMember(j, "poll")) status.poll = pollFrom(*poll);
  // Mastodon never nests boosts, so a nested one is ignored.
  if (const json* reblog = objectMember(j, "reblog"); reblog && allowReblog)
    status.reblog = std::make_shared<const Status>(statusFrom(*reblog, false));
  return status;
}

NotificationType notificationTypeFrom(std::string_view type) {
  if (type == "mention") return NotificationType::Mention;
  if (type == "status") return NotificationType::Status;
  if (type == "reblog") return NotificationType::Reblog;
  if (type == "follow") return NotificationType::Follow;
  if (type == "follow_request") return NotificationType::FollowRequest;
  if (type == "favourite") return NotificationType::Favourite;
  if (type == "poll") return NotificationType::Poll;
  if (type == "update") return NotificationType::Update;
  return NotificationType::Other;
}

Notification notificationFrom(const json& j) {
  Notification notification;
  notification.id = identifier(j, "id");
  notification.type = notificationTypeFrom(text(j, "type"));
  notification.createdAt = text(j, "created_at");
  if (const json* account = objectMember(j, "account"))
    notification.account = accountFrom(*account);
  if (const json* status = objectMember(j, "status")) notification.status = statusFrom(*status);
  return notification;
}

json parseDocument(std::string_view body) {
  try {
    return json::parse(body);
  } catch (const json::exception& e) {
    throw ApiError(ErrorKind::Parse, e.what());
  }
}

json parseObject(std::string_view body) {
  json document = parseDocument(body);
  if (!document.is_object()) throw ApiError(ErrorKind::Parse, "expected a JSON object");
  return document;
}

template <typename Parse>
auto parseArray(std::string_view body, Parse parse) {
  const json document = parseDocument(body);
  if (!document.is_array()) throw ApiError(ErrorKind::Parse, "expected a JSON array");
  std::vector<decltype(parse(document))> result;
  for (const json& element : document)
    if (element.is_object()) result.push_back(parse(element));
  return result;
}

}  // namespace

Account parseAccount(std::string_view json) { return accountFrom(parseObject(json)); }

Status parseStatus(std::string_view json) { return statusFrom(parseObject(json)); }

std::vector<Status> parseStatuses(std::string_view json) {
  return parseArray(json, [](const nlohmann::json& j) { return statusFrom(j); });
}

std::vector<Notification> parseNotifications(std::string_view json) {
  return parseArray(json, notificationFrom);
}

std::vector<CustomEmoji> parseCustomEmojis(std::string_view json) {
  return parseArray(json, emojiFrom);
}

SearchResults parseSearchResults(std::string_view json) {
  const nlohmann::json j = parseObject(json);
  SearchResults results;
  results.accounts = list(j, "accounts", accountFrom);
  results.statuses = list(j, "statuses", [](const nlohmann::json& s) { return statusFrom(s); });
  results.hashtags = list(j, "hashtags", tagFrom);
  return results;
}

Instance parseInstance(std::string_view json) {
  const nlohmann::json j = parseObject(json);
  Instance instance;
  instance.domain = text(j, "domain");
  if (instance.domain.empty()) instance.domain = text(j, "uri");
  // Some servers put a URL rather than a domain into the legacy "uri".
  for (std::string_view scheme : {"https://", "http://"}) {
    if (std::string_view(instance.domain).starts_with(scheme)) {
      instance.domain.erase(0, scheme.size());
      instance.domain = instance.domain.substr(0, instance.domain.find('/'));
    }
  }
  instance.title = text(j, "title");
  instance.version = text(j, "version");
  instance.description = text(j, "description");
  if (instance.description.empty()) instance.description = text(j, "short_description");
  if (const nlohmann::json* configuration = objectMember(j, "configuration")) {
    if (const nlohmann::json* statuses = objectMember(*configuration, "statuses")) {
      if (const int max = integer(*statuses, "max_characters"); max > 0)
        instance.maxCharacters = max;
      if (const int reserved = integer(*statuses, "characters_reserved_per_url"); reserved > 0)
        instance.charactersReservedPerUrl = reserved;
    }
  }
  if (const int max = integer(j, "max_toot_chars"); max > 0) instance.maxCharacters = max;
  return instance;
}

}  // namespace turbotoot::mastodon
