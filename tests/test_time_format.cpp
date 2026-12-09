#include "core/time_format.hpp"

#include <doctest.h>

using namespace turbotoot::timefmt;

namespace {

std::string utc(std::string_view text) {
  const auto time = parse(text);
  REQUIRE(time);
  return format(*time, Zone::Utc);
}

}  // namespace

TEST_CASE("parse accepts the timestamp forms used by Mastodon") {
  CHECK(utc("2025-01-26T10:24:00.000Z") == "2025-01-26 10:24");
  CHECK(utc("2025-01-26T10:24:59Z") == "2025-01-26 10:24");
  CHECK(utc("2025-01-26T12:24:00+02:00") == "2025-01-26 10:24");
  CHECK(utc("2025-01-26T00:30:00-0130") == "2025-01-26 02:00");
  CHECK(utc("2025-12-31T23:59:00.123456-01:00") == "2026-01-01 00:59");
  CHECK(utc("2016-03-16") == "2016-03-16 00:00");
}

TEST_CASE("parse rejects malformed timestamps") {
  for (std::string_view bad : {"", "garbage", "2025-02-30T00:00:00Z", "2025-01-26T24:00:00Z",
                               "2025-01-26T10:60:00Z", "2025-01-26T10:24:00Zjunk",
                               "2025-01-26T10:24:00", "2025-1-26T10:24:00Z"}) {
    CAPTURE(bad);
    CHECK_FALSE(parse(bad));
  }
}

TEST_CASE("formatRfc3339 round-trips through parse") {
  const auto time = parse("2025-01-26T10:24:05Z");
  REQUIRE(time);
  CHECK(formatRfc3339(*time) == "2025-01-26T10:24:05.000Z");
  CHECK(parse(formatRfc3339(*time)) == time);
}

TEST_CASE("parsed timestamps order chronologically") {
  CHECK(*parse("2025-01-26T09:58:00Z") < *parse("2025-01-26T10:17:00Z"));
  CHECK(*parse("2025-01-26T11:00:00+01:00") == *parse("2025-01-26T10:00:00Z"));
}
