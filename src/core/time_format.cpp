#include "core/time_format.hpp"

#include <fmt/format.h>

#include <ctime>

#include "core/strings.hpp"

namespace turbotoot::timefmt {

std::optional<Timestamp> parse(std::string_view text) {
  using namespace std::chrono;
  std::size_t pos = 0;
  auto number = [&](std::size_t digits) -> std::optional<int> {
    if (text.size() - pos < digits) return std::nullopt;
    int value = 0;
    for (std::size_t i = 0; i < digits; ++i) {
      const char c = text[pos + i];
      if (!strings::isAsciiDigit(c)) return std::nullopt;
      value = value * 10 + (c - '0');
    }
    pos += digits;
    return value;
  };
  auto accept = [&](std::string_view chars) {
    if (pos < text.size() && chars.find(text[pos]) != std::string_view::npos) return ++pos, true;
    return false;
  };

  const auto y = number(4);
  if (!y || !accept("-")) return std::nullopt;
  const auto m = number(2);
  if (!m || !accept("-")) return std::nullopt;
  const auto d = number(2);
  if (!d) return std::nullopt;
  const year_month_day date{year{*y}, month{static_cast<unsigned>(*m)},
                            day{static_cast<unsigned>(*d)}};
  if (!date.ok()) return std::nullopt;
  if (pos == text.size()) return sys_days{date};

  if (!accept("Tt ")) return std::nullopt;
  const auto hh = number(2);
  if (!hh || !accept(":")) return std::nullopt;
  const auto mm = number(2);
  if (!mm) return std::nullopt;
  int ss = 0;
  if (accept(":")) {
    const auto s = number(2);
    if (!s) return std::nullopt;
    ss = *s;
    if (accept(".,"))
      while (pos < text.size() && strings::isAsciiDigit(text[pos])) ++pos;
  }
  if (*hh > 23 || *mm > 59 || ss > 60) return std::nullopt;

  seconds offset{0};
  if (pos < text.size() && (text[pos] == '+' || text[pos] == '-')) {
    const bool negative = text[pos++] == '-';
    const auto oh = number(2);
    accept(":");
    const auto om = number(2);
    if (!oh || !om || *oh > 23 || *om > 59) return std::nullopt;
    offset = hours(*oh) + minutes(*om);
    if (negative) offset = -offset;
  } else if (!accept("Zz")) {
    return std::nullopt;
  }
  if (pos != text.size()) return std::nullopt;
  return sys_days{date} + hours(*hh) + minutes(*mm) + seconds(ss) - offset;
}

namespace {

struct CivilTime {
  int year;
  unsigned month, day;
  long hours, minutes, seconds;
};

CivilTime toCivilUtc(Timestamp time) {
  using namespace std::chrono;
  const auto midnight = floor<days>(time);
  const year_month_day date{midnight};
  const hh_mm_ss clock{time - midnight};
  return {static_cast<int>(date.year()), static_cast<unsigned>(date.month()),
          static_cast<unsigned>(date.day()), long(clock.hours().count()),
          long(clock.minutes().count()), long(clock.seconds().count())};
}

}  // namespace

std::string formatRfc3339(Timestamp time) {
  const CivilTime t = toCivilUtc(time);
  return fmt::format("{:04}-{:02}-{:02}T{:02}:{:02}:{:02}.000Z", t.year, t.month, t.day, t.hours,
                     t.minutes, t.seconds);
}

std::string format(Timestamp time, Zone zone) {
  using namespace std::chrono;
  if (zone == Zone::Utc) {
    const CivilTime t = toCivilUtc(time);
    return fmt::format("{:04}-{:02}-{:02} {:02}:{:02}", t.year, t.month, t.day, t.hours, t.minutes);
  }
  const std::time_t seconds = system_clock::to_time_t(time);
  std::tm local{};
#ifdef _WIN32
  localtime_s(&local, &seconds);
#else
  localtime_r(&seconds, &local);
#endif
  return fmt::format("{:04}-{:02}-{:02} {:02}:{:02}", local.tm_year + 1900, local.tm_mon + 1,
                     local.tm_mday, local.tm_hour, local.tm_min);
}

}  // namespace turbotoot::timefmt
