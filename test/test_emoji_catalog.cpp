#include "core/emoji_catalog.hpp"

#include <doctest.h>

#include <string>
#include <vector>

using namespace turbotoot;

namespace {

mastodon::CustomEmoji emoji(std::string shortcode, std::string category, bool visible = true) {
  return {std::move(shortcode), "url", "static", std::move(category), visible};
}

std::vector<std::string> shortcodes(const EmojiCatalog& catalog, std::string_view query) {
  std::vector<std::string> result;
  for (std::size_t index : catalog.search(query)) result.push_back(catalog[index].shortcode);
  return result;
}

const EmojiCatalog catalog({
    emoji("floppy", "Retro"),
    emoji("blobcat_heart", "Blobs"),
    emoji("catjam", "Cats"),
    emoji("blob_smile", "Blobs"),
    emoji("hidden_cat", "Cats", false),
    emoji("BlobCat", "Blobs"),
});

}  // namespace

TEST_CASE("the catalog hides picker-invisible emojis and sorts by category") {
  CHECK(catalog.size() == 5);
  CHECK(shortcodes(catalog, "") ==
        std::vector<std::string>{"blob_smile", "BlobCat", "blobcat_heart", "catjam", "floppy"});
  CHECK(catalog.find("catjam") != nullptr);
  CHECK(catalog.find("hidden_cat") == nullptr);
}

TEST_CASE("search ranks exact, prefix, word and substring matches") {
  CHECK(shortcodes(catalog, "cat") == std::vector<std::string>{"catjam", "BlobCat", "blobcat_heart"});
  CHECK(shortcodes(catalog, ":BLOBCAT:") == std::vector<std::string>{"BlobCat", "blobcat_heart"});
  CHECK(shortcodes(catalog, "smile") == std::vector<std::string>{"blob_smile"});
  CHECK(shortcodes(catalog, "heart") == std::vector<std::string>{"blobcat_heart"});
  CHECK(shortcodes(catalog, "retro") == std::vector<std::string>{"floppy"});
  CHECK(shortcodes(catalog, "zzz").empty());
}
