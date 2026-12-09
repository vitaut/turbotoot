#include "core/mastodon_json.hpp"

#include <doctest.h>

#include "core/error.hpp"

using namespace turbotoot;
using namespace turbotoot::mastodon;

namespace {

constexpr std::string_view boost = R"({
  "id": "113000000000000200",
  "created_at": "2025-01-26T10:30:00.000Z",
  "visibility": "public",
  "account": {"id": "7", "username": "dos", "acct": "dos@retrocomp.social",
              "display_name": "DOS Fan", "avatar": "https://img/dos.png", "bot": false},
  "content": "",
  "reblog": {
    "id": "113000000000000100",
    "uri": "https://fosstodon.org/users/retro/statuses/1",
    "url": "https://fosstodon.org/@retro/1",
    "created_at": "2025-01-26T10:24:00.000Z",
    "account": {"id": "42", "username": "retro", "acct": "retro@fosstodon.org",
                "display_name": "Retro \u0007Computing", "avatar_static": "https://img/retro.png",
                "followers_count": 1200, "emojis": [{"shortcode": "floppy", "url": "u", "static_url": "s"}]},
    "content": "<p>It compiles. Ship it.</p>",
    "spoiler_text": "",
    "visibility": "unlisted",
    "sensitive": false,
    "language": "en",
    "in_reply_to_id": null,
    "replies_count": 7,
    "reblogs_count": 42,
    "favourites_count": 120,
    "reblogged": true,
    "favourited": false,
    "bookmarked": true,
    "media_attachments": [{"id": "9", "type": "image", "url": "https://img/a.png",
                           "preview_url": "https://img/a-small.png", "description": "A cat"}],
    "mentions": [{"id": "1", "username": "pascal", "acct": "pascal@mastodon.social", "url": "u"}],
    "tags": [{"name": "retro", "url": "https://fosstodon.org/tags/retro"}],
    "emojis": [{"shortcode": "blobcat", "url": "https://img/blobcat.gif",
                "static_url": "https://img/blobcat.png", "visible_in_picker": true}],
    "poll": {"id": "3", "expires_at": "2025-01-27T10:24:00.000Z", "expired": false,
             "multiple": false, "votes_count": 10, "voted": true, "own_votes": [1],
             "options": [{"title": "Yes", "votes_count": 7}, {"title": "No", "votes_count": null}]}
  }
})";

}  // namespace

TEST_CASE("parseStatus reads boosts and all nested entities") {
  const Status status = parseStatus(boost);
  CHECK(status.id == "113000000000000200");
  CHECK(status.account.acct == "dos@retrocomp.social");
  REQUIRE(status.reblog);
  const Status& shown = status.shown();
  CHECK(&shown == status.reblog.get());
  CHECK(shown.id == "113000000000000100");
  CHECK(shown.content == "<p>It compiles. Ship it.</p>");
  CHECK(shown.visibility == Visibility::Unlisted);
  CHECK(shown.inReplyToId.empty());
  CHECK(shown.repliesCount == 7);
  CHECK(shown.reblogsCount == 42);
  CHECK(shown.favouritesCount == 120);
  CHECK(shown.reblogged);
  CHECK_FALSE(shown.favourited);
  CHECK(shown.bookmarked);
  CHECK(shown.account.displayName == "Retro Computing");  // Control characters are dropped.
  CHECK(shown.account.followersCount == 1200);
  REQUIRE(shown.account.emojis.size() == 1);
  CHECK(shown.account.emojis[0].shortcode == "floppy");
  REQUIRE(shown.mediaAttachments.size() == 1);
  CHECK(shown.mediaAttachments[0].description == "A cat");
  REQUIRE(shown.mentions.size() == 1);
  CHECK(shown.mentions[0].acct == "pascal@mastodon.social");
  REQUIRE(shown.tags.size() == 1);
  CHECK(shown.tags[0].name == "retro");
  REQUIRE(shown.emojis.size() == 1);
  CHECK(shown.emojis[0].staticUrl == "https://img/blobcat.png");
  REQUIRE(shown.poll);
  CHECK(shown.poll->votesCount == 10);
  CHECK(shown.poll->ownVotes == std::vector<int>{1});
  REQUIRE(shown.poll->options.size() == 2);
  CHECK(shown.poll->options[0].votesCount == 7);
  CHECK_FALSE(shown.poll->options[1].votesCount);
}

TEST_CASE("missing, null and mistyped fields fall back to defaults") {
  const Status status = parseStatus(R"({"id": 12345, "reblogs_count": "many", "reblog": null,
                                        "visibility": "secret", "poll": null, "tags": {}})");
  CHECK(status.id == "12345");
  CHECK(status.reblogsCount == 0);
  CHECK_FALSE(status.reblog);
  CHECK(status.visibility == Visibility::Public);
  CHECK_FALSE(status.poll);
  CHECK(status.tags.empty());
  CHECK(status.account.acct.empty());
}

TEST_CASE("malformed responses throw parse errors") {
  auto kindOf = [](auto parse) {
    try {
      parse();
    } catch (const ApiError& e) {
      return e.error().kind;
    }
    return ErrorKind::Internal;
  };
  CHECK(kindOf([] { parseStatuses("[{"); }) == ErrorKind::Parse);
  CHECK(kindOf([] { parseStatuses(R"({"error": "nope"})"); }) == ErrorKind::Parse);
  CHECK(kindOf([] { parseStatus("[]"); }) == ErrorKind::Parse);
  CHECK(kindOf([] { parseStatus("\"\xFF\""); }) == ErrorKind::Parse);
}

TEST_CASE("parseStatuses skips elements that are not objects") {
  const auto statuses = parseStatuses(R"([{"id": "2"}, 17, null, {"id": "1"}])");
  REQUIRE(statuses.size() == 2);
  CHECK(statuses[1].id == "1");
}

TEST_CASE("parseNotifications maps notification types") {
  const auto notifications = parseNotifications(R"([
    {"id": "1", "type": "mention", "account": {"acct": "a"}, "status": {"id": "10"}},
    {"id": "2", "type": "follow", "account": {"acct": "b"}},
    {"id": "3", "type": "favourite", "account": {"acct": "c"}, "status": {"id": "11"}},
    {"id": "4", "type": "admin.sign_up", "account": {"acct": "d"}}
  ])");
  REQUIRE(notifications.size() == 4);
  CHECK(notifications[0].type == NotificationType::Mention);
  REQUIRE(notifications[0].status);
  CHECK(notifications[0].status->id == "10");
  CHECK(notifications[1].type == NotificationType::Follow);
  CHECK_FALSE(notifications[1].status);
  CHECK(notifications[2].type == NotificationType::Favourite);
  CHECK(notifications[3].type == NotificationType::Other);
}

TEST_CASE("parseCustomEmojis keeps categories and picker visibility") {
  const auto emojis = parseCustomEmojis(R"([
    {"shortcode": "blobcat", "url": "u1", "static_url": "s1", "visible_in_picker": true, "category": "Blobs"},
    {"shortcode": "secret", "url": "u2", "static_url": "s2", "visible_in_picker": false}
  ])");
  REQUIRE(emojis.size() == 2);
  CHECK(emojis[0].category == "Blobs");
  CHECK(emojis[0].visibleInPicker);
  CHECK_FALSE(emojis[1].visibleInPicker);
}

TEST_CASE("parseInstance understands v2, v1 and Pleroma-style responses") {
  const Instance v2 = parseInstance(R"({"domain": "mastodon.social", "title": "Mastodon",
    "version": "4.3.0", "description": "The original server",
    "configuration": {"statuses": {"max_characters": 500, "characters_reserved_per_url": 23}}})");
  CHECK(v2.domain == "mastodon.social");
  CHECK(v2.maxCharacters == 500);

  const Instance v1 = parseInstance(
      R"({"uri": "retro.social", "title": "Retro", "short_description": "Old school"})");
  CHECK(v1.domain == "retro.social");
  CHECK(v1.description == "Old school");
  CHECK(v1.maxCharacters == 500);

  CHECK(parseInstance(R"({"uri": "pleroma.example", "max_toot_chars": 5000})").maxCharacters == 5000);
}

TEST_CASE("olderId compares snowflake ids numerically") {
  CHECK(olderId("99", "100"));
  CHECK(olderId("113000000000000100", "113000000000000200"));
  CHECK_FALSE(olderId("200", "200"));
  CHECK_FALSE(olderId("1000", "999"));
}
