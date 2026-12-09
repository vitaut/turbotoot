#include "mock/mock_backend.hpp"

#include <doctest.h>

#include <algorithm>

#include "core/error.hpp"
#include "core/html.hpp"
#include "core/image.hpp"
#include "mock/resources.hpp"

using namespace turbotoot;
using mastodon::Status;

namespace {

ErrorKind failure(auto call) {
  try {
    call();
  } catch (const ApiError& e) {
    return e.error().kind;
  }
  FAIL("expected an ApiError");
  return ErrorKind::Internal;
}

NewStatus draft(std::string text) {
  NewStatus status;
  status.text = std::move(text);
  return status;
}

bool newestFirst(const std::vector<Status>& statuses) {
  return std::is_sorted(statuses.begin(), statuses.end(), [](const Status& a, const Status& b) {
    return mastodon::olderId(b.id, a.id);
  });
}

// Returns the newest page of a timeline.
std::vector<Status> newest(MockBackend& backend, TimelineKind kind, int limit = 20) {
  return backend.timeline(kind, {{}, limit}).items;
}

}  // namespace

TEST_CASE("every embedded sample file is present") {
  for (std::string_view file : {"instance.json", "account.json", "home.json", "local.json",
                                "federated.json", "notifications.json", "custom_emojis.json"})
    CHECK(resources::find(std::string("data/mock/") + std::string(file)));
  CHECK_FALSE(resources::find("data/mock/missing.json"));
}

TEST_CASE("the sample instance and account load") {
  MockBackend backend;
  CHECK(backend.instance().domain == "turbotoot.example");
  CHECK(backend.instance().maxCharacters == 500);
  CHECK(backend.verifyCredentials().acct == "sysop");
  CHECK(backend.customEmojis().size() > 30);
}

TEST_CASE("timelines are paginated newest first") {
  MockBackend backend;
  const auto first = backend.timeline(TimelineKind::Federated, {});
  REQUIRE(first.items.size() == 20);
  CHECK(newestFirst(first.items));
  CHECK(first.items.front().account.acct == "retro@fosstodon.org");
  CHECK(first.next == first.items.back().id);

  const auto second = backend.timeline(TimelineKind::Federated, {first.next, 20});
  REQUIRE_FALSE(second.items.empty());
  CHECK(mastodon::olderId(second.items.front().id, first.items.back().id));
  const auto third = backend.timeline(TimelineKind::Federated, {second.next, 20});
  CHECK(third.items.empty());
  CHECK(third.next.empty());

  const auto home = newest(backend, TimelineKind::Home, 50);
  CHECK(std::any_of(home.begin(), home.end(), [](const Status& s) { return s.reblog != nullptr; }));
  const auto local = newest(backend, TimelineKind::Local, 50);
  CHECK(std::all_of(local.begin(), local.end(),
                    [](const Status& s) { return s.account.acct.find('@') == std::string::npos; }));
}

TEST_CASE("bookmarks and favourites collect the flagged statuses") {
  MockBackend backend;
  const auto bookmarks = newest(backend, TimelineKind::Bookmarks);
  REQUIRE_FALSE(bookmarks.empty());
  CHECK(std::all_of(bookmarks.begin(), bookmarks.end(), [](const Status& s) { return s.bookmarked; }));
  CHECK(newestFirst(bookmarks));

  const Status unmarked = newest(backend, TimelineKind::Federated).front();
  REQUIRE_FALSE(unmarked.bookmarked);
  CHECK(backend.setBookmarked(unmarked.id, true).bookmarked);
  CHECK(newest(backend, TimelineKind::Bookmarks).front().id == unmarked.id);
}

TEST_CASE("interactions update every copy of a status") {
  MockBackend backend;
  const Status before = newest(backend, TimelineKind::Federated).front();
  const Status after = backend.setFavourited(before.id, true);
  CHECK(after.favourited);
  CHECK(after.favouritesCount == before.favouritesCount + 1);
  CHECK(backend.setFavourited(before.id, true).favouritesCount == after.favouritesCount);
  const Status inHome = newest(backend, TimelineKind::Home).front();
  CHECK(inHome.id == before.id);
  CHECK(inHome.favourited);

  // Boosted statuses are found inside the boosts that wrap them.
  const auto home = newest(backend, TimelineKind::Home, 50);
  const auto boost = std::find_if(home.begin(), home.end(), [](const Status& s) { return s.reblog; });
  REQUIRE(boost != home.end());
  const Status reblogged = backend.setReblogged(boost->reblog->id, !boost->reblog->reblogged);
  CHECK(reblogged.reblogged != boost->reblog->reblogged);

  CHECK(failure([&] { backend.setFavourited("1", true); }) == ErrorKind::NotFound);
}

TEST_CASE("posting formats the text and adds the status to the timelines") {
  MockBackend backend;
  const Status posted = backend.post({"Hello @ada and @retro@fosstodon.org! #TurboPascal\n\n"
                                      "See https://example.com/a & <b> :blob_smile:",
                                      "", mastodon::Visibility::Public, "", false});
  CHECK(posted.account.acct == "sysop");
  const html::RichText rich = html::toRichText(posted.content);
  CHECK(rich.text ==
        "Hello @ada and @retro! #TurboPascal\n\nSee https://example.com/a & <b> :blob_smile:");
  REQUIRE(rich.styles.size() == 4);
  CHECK(rich.styles[0].style == html::Style::Mention);
  CHECK(rich.styles[2].style == html::Style::Hashtag);
  CHECK(rich.styles[3].style == html::Style::Link);
  REQUIRE(posted.mentions.size() == 2);
  CHECK(posted.mentions[1].acct == "retro@fosstodon.org");
  REQUIRE(posted.tags.size() == 1);
  CHECK(posted.tags[0].name == "turbopascal");
  REQUIRE(posted.emojis.size() == 1);
  CHECK(posted.emojis[0].shortcode == "blob_smile");

  CHECK(newest(backend, TimelineKind::Home).front().id == posted.id);
  CHECK(newest(backend, TimelineKind::Local).front().id == posted.id);

  const Status secret = backend.post({"psst", "", mastodon::Visibility::Unlisted, "", false});
  CHECK(newest(backend, TimelineKind::Home).front().id == secret.id);
  CHECK(newest(backend, TimelineKind::Local).front().id == posted.id);
  CHECK(mastodon::olderId(posted.id, secret.id));
}

TEST_CASE("posting validates the text") {
  MockBackend backend;
  CHECK(failure([&] { backend.post(draft("  \n ")); }) == ErrorKind::Http);
  CHECK(failure([&] { backend.post(draft(std::string(501, 'x'))); }) == ErrorKind::Http);
  CHECK_NOTHROW(backend.post(draft(std::string(500, 'x'))));
}

TEST_CASE("replies increment the reply count of their parent") {
  MockBackend backend;
  const Status parent = newest(backend, TimelineKind::Federated).front();
  backend.post({"@retro agreed", "", mastodon::Visibility::Public, parent.id, false});
  const auto federated = newest(backend, TimelineKind::Federated);
  const auto updated = std::find_if(federated.begin(), federated.end(),
                                    [&](const Status& s) { return s.id == parent.id; });
  REQUIRE(updated != federated.end());
  CHECK(updated->repliesCount == parent.repliesCount + 1);
}

TEST_CASE("search finds statuses, accounts and hashtags") {
  MockBackend backend;
  const SearchResults floppy = backend.search("floppy");
  CHECK_FALSE(floppy.statuses.empty());
  CHECK(std::any_of(floppy.accounts.begin(), floppy.accounts.end(),
                    [](const auto& a) { return a.username == "floppy"; }));

  const SearchResults tag = backend.search("#VGA");
  REQUIRE_FALSE(tag.statuses.empty());
  CHECK(tag.statuses.front().account.username == "vga");
  CHECK(tag.accounts.empty());
  CHECK(backend.search("  ").statuses.empty());
}

TEST_CASE("sample media is served as decodable images") {
  MockBackend backend;
  for (const auto& emoji : backend.customEmojis()) {
    CAPTURE(emoji.shortcode);
    const auto bytes = backend.fetchMedia(emoji.staticUrl);
    const auto decoded = image::decode(bytes);
    REQUIRE(decoded);
    CHECK(decoded->width == 32);
  }
  const auto avatar = backend.verifyCredentials().avatarStatic;
  CHECK(image::decode(backend.fetchMedia(avatar)));
  CHECK(failure([&] { backend.fetchMedia("https://elsewhere.example/a.png"); }) ==
        ErrorKind::NotFound);
}
