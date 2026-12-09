#include "core/vga.h"

#include <span>

namespace turbotoot::vga {
namespace {

std::size_t nearestIn(std::span<const Rgb> colors, Rgb color) noexcept {
  std::size_t best = 0;
  long bestDistance = -1;
  for (std::size_t i = 0; i < colors.size(); ++i) {
    const Rgb& p = colors[i];
    const long redMean = (long(color.r) + p.r) / 2;
    const long dr = long(color.r) - p.r, dg = long(color.g) - p.g, db = long(color.b) - p.b;
    const long distance =
        (((512 + redMean) * dr * dr) >> 8) + 4 * dg * dg + (((767 - redMean) * db * db) >> 8);
    if (bestDistance < 0 || distance < bestDistance) {
      best = i;
      bestDistance = distance;
    }
  }
  return best;
}

}  // namespace

Color nearest(Rgb color) noexcept { return static_cast<Color>(nearestIn(palette, color)); }

Index nearest256(Rgb color) noexcept { return static_cast<Index>(nearestIn(palette256, color)); }

}  // namespace turbotoot::vga
