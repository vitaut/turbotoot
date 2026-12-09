#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <string_view>

#include "core/vga.h"

// The part of the Kitty graphics protocol that shows images through Unicode
// placeholders: the terminal draws a picture in the cells that hold a special
// character, so pictures are text like any other and windows can cover them.
// https://sw.kovidgoyal.net/kitty/graphics-protocol/#unicode-placeholders
namespace turbotoot::kitty {

// The largest image id: a placeholder's foreground colour carries it.
inline constexpr std::uint32_t maxImageId = 0xFFFFFF;

std::string base64(std::span<const std::uint8_t> data);

// Returns the commands that send the PNG file `png` to the terminal as image
// `id` and let placeholders show it fitted into `columns` x `rows` cells.
std::string transmit(std::uint32_t id, std::span<const std::uint8_t> png, int columns, int rows);

// Returns the command that deletes image `id` and frees its memory.
std::string erase(std::uint32_t id);

// The character of the cells an image is shown in, followed by the
// diacritics of the cell's row and column in the image. Rows and columns
// start at 0 and are less than maxPlaceholderIndex.
inline constexpr std::string_view placeholder = "\U0010EEEE";
inline constexpr int maxPlaceholderIndex = 297;
std::string_view diacritic(int index);

// The foreground colour of placeholders for image `id`.
constexpr vga::Rgb imageColor(std::uint32_t id) {
  return {std::uint8_t(id >> 16), std::uint8_t(id >> 8), std::uint8_t(id)};
}

// The environment variables that describe the terminal.
struct Environment {
  std::string_view term;         // TERM
  std::string_view termProgram;  // TERM_PROGRAM
  std::string_view colorTerm;    // COLORTERM
  bool multiplexer = false;      // TMUX or STY is set.
};

// Whether the terminal shows images through placeholders and takes 24-bit
// colours, which carry image ids.
bool showsPlaceholders(const Environment& environment);

}  // namespace turbotoot::kitty
