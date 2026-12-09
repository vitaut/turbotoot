# turbotoot

**The fediverse in glorious 16 colors.**

> **AI-generated:** the code in this repository, along with its tests and
> documentation, was written by an AI coding assistant, with a human directing
> the work.

turbotoot is a terminal Mastodon client with the look and feel of the Borland
Turbo Pascal IDE: a cobalt-blue desktop, overlapping windows with drop shadows,
a gray menu bar and a function-key status line. It is written in C++20 on top of
[Turbo Vision](https://github.com/magiblot/tvision).

![turbotoot showing the federated timeline](doc/screenshot.png)

> **Status:** early. turbotoot signs in to any Mastodon instance, reads its
> timelines and posts, boosts, favourites and bookmarks. Live updates are next,
> see the [roadmap](#roadmap). Until you pick an instance it runs an offline
> demo.

## Features

- Home, local and federated timelines, notifications, bookmarks, favourites and
  search. Older toots load in pages of 20 as you scroll.
- Boosts, favourites, bookmarks and replies. They show up immediately and are
  rolled back if the server refuses them.
- A composer that counts characters the way Mastodon does (grapheme clusters, 23
  per link, remote mentions without their domain), with visibility and content
  warning settings.
- A custom emoji picker: a searchable, keyboard-navigable grid of emoji pictures
  drawn with Unicode block characters in the colors of the VGA palette
  registers, with a text-only mode. Half blocks work in every font; quadrants,
  sextants and octants show more detail in terminals that draw them.
- Avatars drawn the same way, or as initials in text-only mode.
- Toot HTML turned into readable text: paragraphs, line breaks, lists, quotes,
  code, mentions, hashtags and shortened links.
- Text in any script wraps correctly: widths, combining marks and emoji
  sequences follow Unicode 17.
- The details of a 1992 IDE: menu hints in the status line, function keys that
  change with the focused window, commands that gray out when they don't apply,
  Tile and Cascade, DOS shell, movable, resizable and zoomable windows, full
  keyboard control and mouse support.

![The custom emoji picker](doc/emoji-picker.png)

## Building

You need CMake 3.25 or newer, a C++20 compiler, libcurl 7.68 or newer and, on
Linux, the ncurses development files. libcurl comes from the system so that TLS
and certificates stay up to date with it. On Linux, libsecret is used to keep
access tokens in the desktop keyring if it is installed. Everything else is downloaded when
CMake configures the project, pinned to an exact version and checked against
its SHA-256 hash.

| Platform        | Prerequisites                                                                                                          |
| --------------- | ---------------------------------------------------------------------------------------------------------------------- |
| Debian, Ubuntu  | `sudo apt install build-essential cmake pkg-config libncurses-dev libcurl4-openssl-dev libsecret-1-dev` (add `libgpm-dev` for the console mouse) |
| Fedora          | `sudo dnf install gcc-c++ cmake pkgconf ncurses-devel libcurl-devel libsecret-devel`                                                           |
| macOS           | Xcode Command Line Tools, which include libcurl, and `brew install cmake`                                             |

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build   # unit tests
./build/src/turbotoot
```

So far turbotoot has been built and tested on macOS with Apple Clang 21 and
GCC 16. Linux should work the same way. Windows hasn't been tried yet; Turbo
Vision supports the Win32 console and the code avoids POSIX-only APIs.

To build offline, point CMake at local copies of the pinned dependencies with
`FETCHCONTENT_SOURCE_DIR_<NAME>`, where `<NAME>` is `TVISION`, `NLOHMANN_JSON`,
`FMT`, `STB` or `DOCTEST`, for example
`-DFETCHCONTENT_SOURCE_DIR_TVISION=$HOME/src/tvision`.

## Running

```text
turbotoot [--instance=ADDRESS | --demo]
          [--timeline=home|local|federated|notifications|bookmarks|favourites]
          [--text-only] [--ansi-colors] [--latency=MS] [--no-mouse]
          [--blocks=halves|quadrants|sextants|octants]
```

turbotoot opens the instance you used last, or the offline demo the first time.

- `--instance=mastodon.social` connects to a server. Signed out, that gives the
  local and federated timelines and search if the server allows them without
  an account; many large ones don't. File > Connect switches servers while
  turbotoot runs.
- `--demo` runs the offline demo instance.
- `--text-only` replaces pictures with shortcodes and initials, for terminals
  that don't draw half blocks well. You can also switch in Edit > Preferences or
  with Alt+M in the emoji picker.
- `--ansi-colors` uses the terminal's own 16 colors instead of exact VGA ones,
  for terminals without 24-bit color whose theme is already VGA-like. Pictures
  are then drawn in those 16 colors too.
- `--blocks` picks the characters pictures are drawn with: `halves` (the
  default) are in every VGA font; `quadrants`, `sextants` and `octants` show
  2, 3 and 4 times as many pixels if the terminal draws them. Many terminals
  draw quadrants and sextants themselves whatever the font; fewer know the
  octants of Unicode 16 yet. Edit > Preferences shows a preview of each.
- `--latency` sets the simulated round trip of the demo instance (250 ms by
  default), so you can watch toots load.

### Signing in

1. Choose File > Sign in and enter your instance, such as `mastodon.social`.
2. turbotoot opens your instance's authorization page in the web browser. Log
   in there if needed and choose Authorize. If no browser opens, as over SSH,
   use Copy link and open the page on any device.
3. Type or paste the code the page shows into turbotoot and choose Sign in.

turbotoot asks for the scopes `read`, `write:statuses`, `write:favourites` and
`write:bookmarks`. It remembers the account, so the next start opens the same
instance signed in. File > Sign out forgets it and asks the instance to
invalidate the token.

The access token is kept in the macOS keychain, or on Linux in the Secret
Service (GNOME Keyring, KWallet) when turbotoot is built with libsecret. Where
neither is available it goes to `tokens.json`, a file only you can read, next
to `settings.json` in `$XDG_CONFIG_HOME/turbotoot` (usually
`~/.config/turbotoot`). That directory holds the last instance, the account
names and the credentials that each instance issued to turbotoot, but no
tokens. Tokens are only ever sent to the instance they belong to, never to
other instances or to the hosts that serve images. After you rebuild
turbotoot, macOS may ask whether it can use its keychain item again.

To use an access token you created yourself (Preferences > Development on your
instance), put it in the environment. It is used for the `--instance` server
only and is not saved:

```sh
TURBOTOOT_ACCESS_TOKEN=... ./build/src/turbotoot --instance=mastodon.social
```

turbotoot looks best in a terminal with 24-bit color (Turbo Vision uses it when
`COLORTERM` is `truecolor` or `24bit`) and a DOS-style font such as PxPlus IBM
VGA 9x16 from the [Ultimate Oldschool PC Font Pack](https://int10h.org/oldschool-pc-fonts/).

### Keyboard

| Keys                       | Action                                   |
| -------------------------- | ---------------------------------------- |
| F1                         | Keyboard help                            |
| F2                         | Post the toot in the composer            |
| F3                         | Search                                   |
| F4                         | Boost or unboost the selected toot       |
| F5                         | Refresh                                  |
| F6, Shift+F6               | Next, previous window                    |
| Alt+1, Alt+2, Alt+3        | Navigator, timeline, composer            |
| F10 or Alt+red letter      | Menus                                    |
| Up, Down, PgUp, PgDn       | Move through the timeline                |
| Space                      | Show or hide content behind a warning   |
| Ctrl+R, Ctrl+F, Ctrl+B     | Reply, favourite, bookmark               |
| Ctrl+N                     | New toot                                 |
| Ctrl+E                     | Insert a custom emoji                    |
| Ctrl+F5, Alt+F3            | Move or resize, close the window         |
| Alt+X                      | Exit                                     |

## How it works

```text
src/core/  Mastodon entities and JSON parsing, the REST API client, Unicode
           tables, wrapping, HTML conversion, image decoding and half-block
           rendering, emoji search, the background worker pool and the
           session state. No UI or network code.
src/net/   HTTP over libcurl.
src/platform/  The keychains, opening the web browser and the settings
           directory.
src/mock/  The offline demo instance: Mastodon API responses and pixel art
           compiled into the binary.
src/ui/    Turbo Vision windows, views and dialogs.
test/      doctest unit tests for everything in core and mock.
tools/     Generators for the Unicode tables, sample data and pixel art, and
           the screenshot renderer.
```

- **The UI only talks to a `Session`**, which keeps timelines, notifications,
  emojis and images and talks to an abstract `Backend` of blocking Mastodon
  calls. `ApiBackend` implements it with the Mastodon REST API over an abstract
  HTTP client, `CurlClient` in the app and a scripted fake in the tests;
  `MockBackend` serves the demo. Switching instances replaces the backend, and
  answers still on their way from the old one are dropped.
- **Signing in** is OAuth 2 with the out-of-band redirect, so it works on any
  instance without a local web server: turbotoot registers itself with
  `POST /api/v1/apps` once per instance, and the page at `/oauth/authorize`
  shows a code that `/oauth/token` exchanges for an access token. A `Connector`
  does this and remembers the results, with the token in a `SecretStore`.
- **The UI thread never waits for the network.** Backend calls run on a small
  worker pool (`AsyncRunner`). When one finishes, Turbo Vision's event loop is
  woken with `TEventQueue::wakeUp()` and the result is applied in `idle()` on
  the UI thread. Image downloads only run when no API request is waiting.
  Signing in and keychain access run there too. Quitting aborts transfers in
  progress instead of waiting for slow servers.
- **Pages follow the server.** Each page remembers the `max_id` from the
  server's `Link` header, which for bookmarks and favourites is not a status
  id.
- **Failures are values.** Backends throw `ApiError`, which tells network
  errors, HTTP errors, rate limits (with the delay from `Retry-After` or
  `X-RateLimit-Reset`), missing or rejected tokens and malformed responses
  apart, keeping the server's own explanation. It reaches the UI as a failed
  `Result` and shows up in the banner, the timeline or the composer.
- **Text** is UTF-8 throughout. Display widths and grapheme clusters come from
  tables generated from the Unicode 17 database, which pass Unicode's grapheme
  break conformance tests. Widths follow `wcwidth()` conventions like Turbo
  Vision's own drawing, so layout and rendering agree.
- **Pictures** are decoded with stb_image, scaled down by averaging in linear
  light with premultiplied alpha and sharpened a little. Pixel art that was
  enlarged by repeating pixels is only scaled by whole numbers, so it stays
  sharp. Every character cell then shows 2 to 8 pixels in two colors: for each
  cell, turbotoot tries every way of splitting its pixels into two groups and
  keeps the one whose average colors, rounded to the 6 bits per channel of
  the VGA palette registers (or to the 16 text colors with `--ansi-colors`),
  are closest. Picture viewers of the time loaded such colors into the palette
  for every picture.
- **Colors** are written as BIOS attributes (`0x1F` is white on blue) and turned
  into exact VGA RGB values, which Turbo Vision reduces to 256 or 16 colors when
  the terminal has fewer.

## Roadmap

1. ~~UI prototype with sample data.~~
2. ~~Real servers over libcurl: timelines, notifications, search, posting,
   replies, boosts, favourites and bookmarks.~~
3. ~~Signing in: register the app and log in with OAuth on any instance, and
   keep tokens in the system keychain.~~
4. Live updates over the streaming API.
5. A disk cache for avatars and emoji images, which are downloaded again in
   every session for now.

## Dependencies

| Library                                         | Version                     | Purpose              |
| ----------------------------------------------- | --------------------------- | -------------------- |
| [Turbo Vision](https://github.com/magiblot/tvision) | commit `af3a429` (2026-11-14) | Text user interface |
| [{fmt}](https://github.com/fmtlib/fmt)          | 12.2.1                      | Formatting           |
| [nlohmann/json](https://github.com/nlohmann/json) | 3.12.0                    | JSON parsing         |
| [stb_image](https://github.com/nothings/stb)    | 2.34, commit `6b5799b`      | Image decoding       |
| [doctest](https://github.com/doctest/doctest)   | 2.5.3                       | Unit tests           |
| [libcurl](https://curl.se/libcurl/)             | 7.68 or newer, from the system | HTTP              |
| [libsecret](https://gnome.pages.gitlab.gnome.org/libsecret/) | optional, from the system on Linux | Keyring access |

## Regenerating files

- `tools/gen_unicode_tables.py` rebuilds `src/core/unicode_tables.inc` from the
  Unicode Character Database.
- `tools/gen_sample_art.py` draws the avatars and emojis in `assets/`.
- `tools/gen_sample_data.py` writes the demo instance's API responses to
  `data/mock/`.
- `tools/screenshot.py` runs turbotoot in a virtual terminal and renders the
  images in `doc/` (needs `pip install pyte pillow` and a TrueType font). Pass
  `-- --demo` to render the demo instance.

## License

turbotoot is released under the [MIT License](LICENSE).

`test/data/GraphemeBreakTest.txt` is © Unicode, Inc. and distributed under
the [Unicode License](https://www.unicode.org/license.txt). The screenshots are
rendered with PxPlus IBM VGA 9x16 by VileR (CC BY-SA 4.0), which is not part of
this repository.
