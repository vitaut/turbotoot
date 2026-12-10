# turbotoot internals

## Layout

```text
src/core/  Mastodon entities and JSON parsing, the REST API client, Unicode
           tables, wrapping, HTML conversion, image decoding and block
           rendering, Kitty graphics commands, emoji search, the background
           worker pool, the session state and the logo. No UI or network
           code.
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

## How it works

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
  does this and remembers the results, with the token in a `SecretStore`: the
  macOS keychain (through `/usr/bin/security`, so that rebuilds, which get a
  new ad hoc code signature, can still read it without asking), the Secret
  Service on Linux when built with libsecret, or
  `tokens.json` (readable only by you) next to `settings.json` in
  `$XDG_CONFIG_HOME/turbotoot`. Tokens are only ever sent to the instance they
  belong to, never to other instances or to the hosts that serve images.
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
- **Pixels** are shown with the Kitty graphics protocol in terminals that
  support its Unicode placeholders. turbotoot fits each picture to the pixel
  size of its box of cells, sends it once as a PNG, and then draws the
  placeholder character U+10EEEE in the box: the foreground color says which
  image it is and two combining marks say which row and column of it the cell
  shows. As the pictures are ordinary characters, Turbo Vision's windows,
  menus and scrolling cover and move them like any other text.
- **Colors** are written as BIOS attributes (`0x1F` is white on blue) and turned
  into exact VGA RGB values, which Turbo Vision reduces to 256 or 16 colors when
  the terminal has fewer.

## Dependencies

Everything except libcurl and libsecret is downloaded when CMake configures the
project, pinned to an exact version and checked against its SHA-256 hash.
libcurl comes from the system so that TLS and certificates stay up to date with
it.

| Library                                         | Version                     | Purpose              |
| ----------------------------------------------- | --------------------------- | -------------------- |
| [Turbo Vision](https://github.com/magiblot/tvision) | commit `af3a429` (2026-11-14) | Text user interface |
| [{fmt}](https://github.com/fmtlib/fmt)          | 12.2.1                      | Formatting           |
| [nlohmann/json](https://github.com/nlohmann/json) | 3.12.0                    | JSON parsing         |
| [stb_image](https://github.com/nothings/stb)    | 2.34, commit `6b5799b`      | Image decoding       |
| [stb_image_write](https://github.com/nothings/stb) | 1.19, commit `6b5799b` | PNG encoding      |
| [doctest](https://github.com/doctest/doctest)   | 2.5.3                       | Unit tests           |
| [libcurl](https://curl.se/libcurl/)             | 7.68 or newer, from the system | HTTP              |
| [libsecret](https://gnome.pages.gitlab.gnome.org/libsecret/) | optional, from the system on Linux | Keyring access |

To build offline, point CMake at local copies of the pinned dependencies with
`FETCHCONTENT_SOURCE_DIR_<NAME>`, where `<NAME>` is `TVISION`, `NLOHMANN_JSON`,
`FMT`, `STB`, `STB_WRITE` or `DOCTEST`, for example
`-DFETCHCONTENT_SOURCE_DIR_TVISION=$HOME/src/tvision`.

## Regenerating files

- `tools/gen_unicode_tables.py` rebuilds `src/core/unicode_tables.inc` from the
  Unicode Character Database.
- `tools/gen_sample_art.py` draws the avatars and emojis in `assets/`.
- `tools/gen_logo.py` draws `doc/logo.png` from the logo in
  `src/core/logo.cpp`.
- `tools/gen_sample_data.py` writes the demo instance's API responses to
  `data/mock/`.
- `tools/screenshot.py` runs turbotoot in a virtual terminal and renders the
  screenshots in `doc/` (needs `pip install pyte pillow` and a TrueType font). Pass
  `-- --demo` to render the demo instance.
