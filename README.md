<p align="center"><img src="doc/logo.png" alt="turbotoot logo: a trumpeting elephant" width="350"></p>

# turbotoot 0.1

**The fediverse in glorious 16 colors.**

> **AI-generated:** the code in this repository, along with its tests and
> documentation, was written by an AI coding assistant, with a human directing
> the work.

<h3 align="center">WELCOME TO TURBOTOOT VERSION 0.1</h3>

This README file contains important, last-minute information about turbotoot,
the Integrated Toot Environment for Mastodon. Please read it in its entirety
before posting your first toot.

![turbotoot showing the federated timeline](doc/screenshot.png)

## TABLE OF CONTENTS

1. What's in turbotoot
2. System requirements
3. Installation
4. Getting started
5. Hot keys
6. Last-minute notes
7. Troubleshooting
8. Copyright and license

## 1. WHAT'S IN TURBOTOOT

- The Integrated Toot Environment: home, local and federated timelines,
  notifications, bookmarks, favourites and search, in overlapping windows with
  drop shadows. Tile, Cascade, Zoom and DOS Shell included at no extra charge.
- Boost, favourite, bookmark and reply with a single keystroke.
- A composer that counts characters exactly as Mastodon does.
- Avatars and custom emoji in real pixels in kitty, Ghostty and cmux, and in
  block graphics elsewhere, in up to 262,144 colors (that's every color your
  VGA DAC can show).
- Text in any script, wrapped to Unicode 17.
- An offline demo instance, for evaluating turbotoot without a modem.
- Renders toots at speeds previously thought impossible on a 4.77 MHz IBM PC.
  (Not tested on a 4.77 MHz IBM PC.)

![The custom emoji picker](doc/emoji-picker.png)

## 2. SYSTEM REQUIREMENTS

- An IBM PC or 100% compatible terminal emulator with 80 columns or more.
  24-bit color and a DOS-style font such as PxPlus IBM VGA 9x16 from the
  [Ultimate Oldschool PC Font Pack](https://int10h.org/oldschool-pc-fonts/)
  are strongly recommended.
- macOS (tested) or Linux (should work). Windows has not been tried yet.
- CMake 3.25, a C++20 compiler, libcurl 7.68 and, on Linux, ncurses.
  libsecret is optional and keeps your access token in the desktop keyring.
- Memory: considerably more than 640K.
- Math coprocessor: not required. turbotoot does no floating-point math on
  your follower count.
- Mouse: optional. Microsoft compatible, or any mouse your terminal pretends
  is one.
- Modem: 2400 baud or faster. The federated timeline is busy.

## 3. INSTALLATION

Install the prerequisites:

- Debian, Ubuntu: `sudo apt install build-essential cmake pkg-config libncurses-dev libcurl4-openssl-dev libsecret-1-dev`
- Fedora: `sudo dnf install gcc-c++ cmake pkgconf ncurses-devel libcurl-devel libsecret-devel`
- macOS: the Xcode Command Line Tools and `brew install cmake`

Then build:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build
./build/src/turbotoot
```

All other dependencies are downloaded at pinned versions and checked against
their SHA-256 hashes. See [doc/internals.md](doc/internals.md) for how
turbotoot works.

## 4. GETTING STARTED

The first time, turbotoot runs the offline demo. To sign in, choose
File > Sign in and enter your instance, such as `mastodon.social`; then
authorize turbotoot in the web browser and type in the code it shows. If no
browser opens, as over SSH, use Copy link and open the page on any device.
turbotoot keeps the token in the system keychain and opens the same instance
next time. File > Sign out forgets it.

| Option               | Effect                                                         |
| -------------------- | -------------------------------------------------------------- |
| `--instance=ADDRESS` | Connect to an instance (signed out: public timelines only)     |
| `--demo`             | Run the offline demo instance                                  |
| `--timeline=NAME`    | Start with `home`, `local`, `federated`, `notifications`, `bookmarks` or `favourites` |
| `--pictures=STYLE`   | Draw pictures with `pixels` (default in kitty and Ghostty), or with block characters: `halves` (default elsewhere), or `quadrants`, `sextants` or `octants` for more detail if your terminal draws them |
| `--text-only`        | Show shortcodes and initials instead of pictures               |
| `--ansi-colors`      | Use the terminal's 16 colors instead of exact VGA ones         |
| `--latency=MS`       | Slow the demo down so you can watch toots load                 |
| `--no-mouse`         | Ignore the mouse                                               |

To use an access token of your own, set `TURBOTOOT_ACCESS_TOKEN` and pass
`--instance`.

## 5. HOT KEYS

| Keys                   | Action                              |
| ---------------------- | ----------------------------------- |
| F1                     | Help                                |
| F2                     | Post                                |
| F3                     | Search                              |
| F4                     | Boost                               |
| F5                     | Refresh                             |
| F6, Shift+F6           | Next, previous window               |
| F10 or Alt+red letter  | Menus                               |
| Ctrl+N                 | New toot                            |
| Ctrl+R, Ctrl+F, Ctrl+B | Reply, favourite, bookmark          |
| Ctrl+E                 | Insert a custom emoji               |
| Space                  | Show or hide a content warning      |
| Alt+X                  | Exit to DOS                         |

## 6. LAST-MINUTE NOTES

- This is an early version. Live updates over the streaming API and a disk
  cache for images are planned for a future release.
- If you signed in with an earlier build, macOS asks once whether "security"
  may use the saved token. Choose Always Allow, or sign out and sign in again.
- Pixels need a terminal that speaks the Kitty graphics protocol with Unicode
  placeholders, such as kitty, Ghostty or cmux, and not inside tmux or screen.
  Octants need a terminal that knows Unicode 16. Edit > Preferences shows a
  preview of each style, so you can see what your terminal draws.
- Runtime error 200 on fast machines does not occur, as turbotoot is not
  written in Turbo Pascal.

## 7. TROUBLESHOOTING

**Q: Everything is blue.**\
A: That is correct.

**Q: How do I edit a toot after posting it?**\
A: As in 1990, you post a correction.

**Q: Can I turn off the elephant?**\
A: No.

## 8. COPYRIGHT AND LICENSE

turbotoot is released under the [MIT License](LICENSE). In the spirit of
Borland's No-Nonsense License Statement: treat turbotoot just like a toot.
Boost it as often as you like, but don't delete it out from under people.

`test/data/GraphemeBreakTest.txt` is © Unicode, Inc., under the
[Unicode License](https://www.unicode.org/license.txt). The screenshots use
PxPlus IBM VGA 9x16 by VileR (CC BY-SA 4.0), which is not part of this
repository.

turbotoot is a tribute, not a Borland product. Borland and Turbo Pascal are
trademarks of their respective owners, who have not endorsed this.
