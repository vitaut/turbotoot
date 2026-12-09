#include <fmt/format.h>

#include <charconv>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <variant>

#include "core/api_backend.hpp"
#include "core/compose.hpp"
#include "core/error.hpp"
#include "core/strings.hpp"
#include "mock/mock_backend.hpp"
#include "net/curl_client.hpp"
#include "ui/app.hpp"
#include "ui/art.hpp"
#include "ui/theme.hpp"

namespace {

using namespace turbotoot;

constexpr std::string_view usage = R"(Usage: turbotoot [options]

A Mastodon client for the terminal in the style of Turbo Pascal. Without
--instance it runs against a built-in offline demo instance.

Options:
  --instance=ADDRESS  connect to a Mastodon instance such as mastodon.social
  --timeline=NAME     start with home, local, federated, notifications,
                      bookmarks or favourites
  --text-only         show avatars and custom emojis as text, not pictures
  --ansi-colors       use the terminal's 16 colors instead of exact VGA colors
  --latency=MS        simulated latency of the demo instance (default 250)
  --no-mouse          ignore the mouse
  -h, --help          show this help and exit
  -v, --version       show the version and exit

Environment:
  TURBOTOOT_ACCESS_TOKEN  access token of your account on the --instance
                          server, from Preferences > Development there.
                          Without it only public timelines can be read.
)";

constexpr std::string_view tokenVariable = "TURBOTOOT_ACCESS_TOKEN";

struct CommandLine {
  ui::Options options;
  bool startSourceGiven = false;
  std::string instance;  // The normalized address, empty for the demo.
  bool plainHttp = false;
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

std::shared_ptr<Backend> connectTo(const std::string& baseUrl, std::string token) {
  net::CurlOptions options;
  options.userAgent = fmt::format("turbotoot/{}", TURBOTOOT_VERSION);
  return std::make_shared<ApiBackend>(std::make_shared<net::CurlClient>(std::move(options)),
                                      baseUrl, std::move(token));
}

}  // namespace

int main(int argc, char** argv) {
  const auto parsed = parse(argc, argv);
  if (const int* exitCode = std::get_if<int>(&parsed)) return *exitCode;
  CommandLine commandLine = std::get<CommandLine>(parsed);

  const char* tokenValue = std::getenv(std::string(tokenVariable).c_str());
  const std::string token(strings::trim(tokenValue ? tokenValue : ""));
  // The token belongs to the --instance server and is never sent elsewhere.
  commandLine.options.connect = [instance = commandLine.instance, token](const std::string& address) {
    return connectTo("https://" + address, address == instance ? token : std::string());
  };

  std::shared_ptr<Backend> backend;
  try {
    if (commandLine.instance.empty()) {
      const std::chrono::milliseconds latency(commandLine.latencyMs);
      backend = std::make_shared<MockBackend>(MockOptions{latency, latency / 2});
    } else {
      backend = connectTo((commandLine.plainHttp ? "http://" : "https://") + commandLine.instance, token);
    }
  } catch (const ApiError& e) {
    fmt::print(stderr, "turbotoot: {}\n", describe(e.error()));
    return 1;
  }
  if (!backend->signedIn() && !commandLine.startSourceGiven)
    commandLine.options.startSource = ui::Source::Local;

  ui::setShowImages(!commandLine.textOnly);
  ui::setColorMode(commandLine.ansiColors ? ui::ColorMode::Terminal : ui::ColorMode::Vga);

  auto* app = new ui::Application(std::move(backend), std::move(commandLine.options));
  app->run();
  TObject::destroy(app);
  return 0;
}
