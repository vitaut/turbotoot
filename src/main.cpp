#include <fmt/format.h>

#include <charconv>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <variant>

#include "core/compose.h"
#include "core/connector.h"
#include "core/error.h"
#include "core/strings.h"
#include "mock/mock_backend.h"
#include "net/curl_client.h"
#include "platform/platform.h"
#include "ui/app.h"
#include "ui/art.h"
#include "ui/theme.h"

namespace {

using namespace turbotoot;

constexpr std::string_view usage = R"(Usage: turbotoot [options]

A Mastodon client for the terminal in the style of Turbo Pascal. It opens the
instance used last time, or a built-in offline demo instance the first time.
Sign in with File > Sign in.

Options:
  --instance=ADDRESS  connect to a Mastodon instance such as mastodon.social
  --demo              use the offline demo instance
  --timeline=NAME     start with home, local, federated, notifications,
                      bookmarks or favourites
  --text-only         show avatars and custom emojis as text, not pictures
  --ansi-colors       use the terminal's 16 colors instead of exact VGA colors
  --pictures=STYLE    draw pictures with pixels (the default in kitty and
                      Ghostty), or with blocks: halves (the default elsewhere,
                      in every font), or quadrants, sextants or octants, which
                      show more detail if the terminal draws them
  --latency=MS        simulated latency of the demo instance (default 250)
  --no-mouse          ignore the mouse
  -h, --help          show this help and exit
  -v, --version       show the version and exit

Environment:
  TURBOTOOT_ACCESS_TOKEN  access token to use on the --instance server
                          instead of signing in, from Preferences >
                          Development there
)";

constexpr std::string_view tokenVariable = "TURBOTOOT_ACCESS_TOKEN";

struct CommandLine {
  ui::Options options;
  bool startSourceGiven = false;
  std::string instance;  // The normalized address, empty if not given.
  bool plainHttp = false;
  bool demo = false;
  bool textOnly = false;
  bool ansiColors = false;
  std::optional<ui::PictureStyle> pictureStyle;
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

std::optional<ui::PictureStyle> parsePictureStyle(std::string_view name) {
  if (name == "halves") return ui::PictureStyle::Halves;
  if (name == "quadrants") return ui::PictureStyle::Quadrants;
  if (name == "sextants") return ui::PictureStyle::Sextants;
  if (name == "octants") return ui::PictureStyle::Octants;
  if (name == "pixels") return ui::PictureStyle::Pixels;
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
    } else if (arg == "--demo") {
      result.demo = true;
    } else if (arg == "--no-mouse") {
      result.options.mouse = false;
    } else if (const auto address = value("--instance")) {
      const auto instance = compose::normalizeInstance(*address);
      if (!instance) {
        fmt::print(stderr, "turbotoot: '{}' is not an instance address\n", *address);
        return 2;
      }
      result.instance = *instance;
      // Plain HTTP only on request, for servers under development.
      result.plainHttp = strings::toLower(strings::trim(*address)).starts_with("http://");
    } else if (const auto name = value("--timeline")) {
      const auto source = parseSource(*name);
      if (!source) {
        fmt::print(stderr, "turbotoot: unknown timeline '{}'\n", *name);
        return 2;
      }
      result.options.startSource = *source;
      result.startSourceGiven = true;
    } else if (const auto kind = value("--pictures")) {
      result.pictureStyle = parsePictureStyle(*kind);
      if (!result.pictureStyle) {
        fmt::print(stderr, "turbotoot: unknown picture style '{}'\n", *kind);
        return 2;
      }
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
  if (result.demo && !result.instance.empty()) {
    fmt::print(stderr, "turbotoot: --demo and --instance cannot be used together\n");
    return 2;
  }
  return result;
}

std::shared_ptr<Connector> makeConnector() {
  const std::filesystem::path directory = platform::configDirectory();
  auto makeClient = [] {
    net::CurlOptions options;
    options.userAgent = fmt::format("turbotoot/{}", TURBOTOOT_VERSION);
    return std::make_shared<net::CurlClient>(std::move(options));
  };
  return std::make_shared<Connector>(makeClient, platform::systemSecretStore(directory / "tokens.json"),
                                     directory / "settings.json");
}

}  // namespace

int main(int argc, char** argv) {
  const auto parsed = parse(argc, argv);
  if (const int* exitCode = std::get_if<int>(&parsed)) return *exitCode;
  CommandLine commandLine = std::get<CommandLine>(parsed);

  auto connector = makeConnector();
  std::string& instance = commandLine.instance;
  if (!instance.empty()) {
    if (commandLine.plainHttp) connector->allowPlainHttp(instance);
    // The token belongs to the --instance server and is never sent elsewhere.
    const char* value = std::getenv(std::string(tokenVariable).c_str());
    const std::string token(strings::trim(value ? value : ""));
    if (!token.empty()) connector->overrideToken(instance, token);
  } else if (!commandLine.demo) {
    instance = connector->lastInstance();
  }
  commandLine.options.connector = connector;
  commandLine.options.instance = instance;

  std::shared_ptr<Backend> backend;
  try {
    if (instance.empty()) {
      const std::chrono::milliseconds latency(commandLine.latencyMs);
      backend = std::make_shared<MockBackend>(MockOptions{latency, latency / 2});
    } else {
      backend = connector->connect(instance);
    }
  } catch (const ApiError& e) {
    fmt::print(stderr, "turbotoot: {}\n", describe(e.error()));
    return 1;
  }
  if (!backend->signedIn() && !commandLine.startSourceGiven)
    commandLine.options.startSource = ui::Source::Local;

  ui::setShowImages(!commandLine.textOnly);
  ui::setPictureStyle(commandLine.pictureStyle.value_or(
      ui::terminalShowsPixels() ? ui::PictureStyle::Pixels : ui::PictureStyle::Halves));
  ui::setColorMode(commandLine.ansiColors ? ui::ColorMode::Terminal : ui::ColorMode::Vga);

  auto* app = new ui::Application(std::move(backend), std::move(commandLine.options));
  app->run();
  TObject::destroy(app);
  return 0;
}
