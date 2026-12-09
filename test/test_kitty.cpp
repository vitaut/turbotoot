#include "core/kitty.h"

#include <doctest.h>

#include <cstdint>
#include <string>
#include <vector>

using namespace turbotoot;

TEST_CASE("base64 pads the last group") {
  auto encode = [](std::string_view text) {
    return kitty::base64({reinterpret_cast<const std::uint8_t*>(text.data()), text.size()});
  };
  CHECK(encode("") == "");
  CHECK(encode("f") == "Zg==");
  CHECK(encode("fo") == "Zm8=");
  CHECK(encode("foo") == "Zm9v");
  CHECK(encode("foobar") == "Zm9vYmFy");
  const std::vector<std::uint8_t> high = {0xFB, 0xFF, 0xBF};
  CHECK(kitty::base64(high) == "+/+/");
}

TEST_CASE("transmit sends the image quietly and places it virtually") {
  const std::vector<std::uint8_t> png = {'P', 'N', 'G'};
  CHECK(kitty::transmit(42, png, 10, 5) ==
        "\x1B_Ga=t,f=100,q=2,i=42,m=0;UE5H\x1B\\"
        "\x1B_Ga=p,U=1,q=2,i=42,c=10,r=5\x1B\\");
}

TEST_CASE("transmit splits long payloads into chunks of 4096") {
  // 3 bytes become 4 characters, so 3072 bytes fill a chunk exactly.
  const std::vector<std::uint8_t> png(3072 * 2 + 3, 0);
  const std::string commands = kitty::transmit(7, png, 2, 1);
  const std::string chunk(4096, 'A');
  CHECK(commands == "\x1B_Ga=t,f=100,q=2,i=7,m=1;" + chunk + "\x1B\\" +
                        "\x1B_Gq=2,m=1;" + chunk + "\x1B\\" +
                        "\x1B_Gq=2,m=0;AAAA\x1B\\"
                        "\x1B_Ga=p,U=1,q=2,i=7,c=2,r=1\x1B\\");

  const std::vector<std::uint8_t> exact(3072, 0);
  CHECK(kitty::transmit(7, exact, 2, 1) ==
        "\x1B_Ga=t,f=100,q=2,i=7,m=0;" + chunk + "\x1B\\" + "\x1B_Ga=p,U=1,q=2,i=7,c=2,r=1\x1B\\");
}

TEST_CASE("erase frees the image") { CHECK(kitty::erase(3) == "\x1B_Ga=d,d=I,q=2,i=3\x1B\\"); }

TEST_CASE("placeholders number rows and columns with diacritics") {
  CHECK(kitty::placeholder == "\xF4\x8E\xBB\xAE");
  CHECK(kitty::diacritic(0) == "\u0305");
  CHECK(kitty::diacritic(1) == "\u030D");
  CHECK(kitty::diacritic(9) == "\u034A");
  CHECK(kitty::diacritic(kitty::maxPlaceholderIndex - 1) == "\U0001D244");
  CHECK(kitty::diacritic(-1).empty());
  CHECK(kitty::diacritic(kitty::maxPlaceholderIndex).empty());
}

TEST_CASE("image ids are carried by the foreground colour") {
  CHECK(kitty::imageColor(0x123456) == vga::Rgb{0x12, 0x34, 0x56});
  CHECK(kitty::imageColor(1) == vga::Rgb{0, 0, 1});
}

TEST_CASE("terminals that show placeholders are recognised") {
  using kitty::Environment;
  CHECK(kitty::showsPlaceholders(Environment{"xterm-kitty", "", "truecolor", false}));
  CHECK(kitty::showsPlaceholders(Environment{"xterm-ghostty", "", "truecolor", false}));
  CHECK(kitty::showsPlaceholders(Environment{"xterm-256color", "ghostty", "24bit", false}));
  CHECK_FALSE(kitty::showsPlaceholders(Environment{"xterm-ghostty", "", "", false}));
  CHECK_FALSE(kitty::showsPlaceholders(Environment{"xterm-ghostty", "", "truecolor", true}));
  CHECK_FALSE(kitty::showsPlaceholders(Environment{"xterm-256color", "WezTerm", "truecolor", false}));
  CHECK_FALSE(kitty::showsPlaceholders(Environment{"xterm-256color", "iTerm.app", "truecolor", false}));
}
