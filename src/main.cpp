#include <fmt/format.h>

#include <charconv>
#include <chrono>
#include <cstdio>
#include <memory>
#include <optional>
#include <string_view>
#include <variant>

#include "core/error.hpp"
#include "mock/mock_backend.hpp"
#include "ui/app.hpp"
#include "ui/art.hpp"
#include "ui/theme.hpp"

namespace {

using namespace turbotoot;

constexpr std::string_view usage = R"(Usage: turbotoot [options]

A Mastodon client for the terminal in the style of Turbo Pascal.
This prototype runs against a built-in offline demo instance.

Options:
  --timeline=NAME   start with home, local, federated, notifications or bookmarks
  --text-only       show avatars and custom emojis as text instead of pictures
  --ansi-colors     use the terminal's 16 colors instead of exact VGA colors
  --latency=MS      simulated network latency of the demo instance (default 250)
  --no-mouse        ignore the mouse
  -h, --help        show this help and exit
  -v, --version     show the version and exit
)";

struct CommandLine {
  ui::Options options;
  bool textOnly = false;
  bool ansiColors = false;
  int latencyMs = 250;
};

std::optional<ui::Source> parseSource(std::string_view name) {
  if (name == "home") return ui::Source::Home;
  if (name == "local") return ui::Source::Local;
  if (name == "federated") return ui::Source::Federated;
  if (name == "notifications") return ui::Source::Notifications;
  if (name == "bookmarks") return ui::Source::Bookmarks;
  if (name == "favourites") return ui::Source::Favourites;
  return std::nullopt;
}

// Returns the parsed command line, or an exit code if the program should stop.
std::variant<CommandLine, int> parse(int argc, char** argv) {
  CommandLine result;
  for (int i = 1; i < argc; ++i) {
    const std::string_view arg = argv[i];
    auto value = [&](std::string_view option) -> std::optional<std::string_view> {
      if (arg.starts_with(option) && arg.size() > option.size() && arg[option.size()] == '=')
        return arg.substr(option.size() + 1);
      return std::nullopt;
    };
    if (arg == "-h" || arg == "--help") {
      fmt::print("{}", usage);
      return 0;
    }
    if (arg == "-v" || arg == "--version") {
      fmt::print("turbotoot {}\n", TURBOTOOT_VERSION);
      return 0;
    }
    if (arg == "--text-only") {
      result.textOnly = true;
    } else if (arg == "--ansi-colors") {
      result.ansiColors = true;
    } else if (arg == "--no-mouse") {
      result.options.mouse = false;
    } else if (const auto name = value("--timeline")) {
      const auto source = parseSource(*name);
      if (!source) {
        fmt::print(stderr, "turbotoot: unknown timeline '{}'\n", *name);
        return 2;
      }
      result.options.startSource = *source;
    } else if (const auto ms = value("--latency")) {
      const auto [end, error] = std::from_chars(ms->data(), ms->data() + ms->size(), result.latencyMs);
      if (error != std::errc() || end != ms->data() + ms->size() || result.latencyMs < 0) {
        fmt::print(stderr, "turbotoot: invalid latency '{}'\n", *ms);
        return 2;
      }
    } else {
      fmt::print(stderr, "turbotoot: unknown option '{}'\n\n{}", arg, usage);
      return 2;
    }
  }
  return result;
}

}  // namespace

int main(int argc, char** argv) {
  const auto parsed = parse(argc, argv);
  if (const int* exitCode = std::get_if<int>(&parsed)) return *exitCode;
  const CommandLine& commandLine = std::get<CommandLine>(parsed);

  std::shared_ptr<Backend> backend;
  try {
    const std::chrono::milliseconds latency(commandLine.latencyMs);
    backend = std::make_shared<MockBackend>(MockOptions{latency, latency / 2});
  } catch (const ApiError& e) {
    fmt::print(stderr, "turbotoot: cannot load the demo instance: {}\n", e.what());
    return 1;
  }

  ui::setShowImages(!commandLine.textOnly);
  ui::setColorMode(commandLine.ansiColors ? ui::ColorMode::Terminal : ui::ColorMode::Vga);

  auto* app = new ui::Application(std::move(backend), commandLine.options);
  app->run();
  TObject::destroy(app);
  return 0;
}
