#include "core/vga.h"

namespace turbotoot::vga {

long distance(Rgb a, Rgb b) noexcept {
  const long redMean = (long(a.r) + b.r) / 2;
  const long dr = long(a.r) - b.r, dg = long(a.g) - b.g, db = long(a.b) - b.b;
  return (((512 + redMean) * dr * dr) >> 8) + 4 * dg * dg + (((767 - redMean) * db * db) >> 8);
}

Color nearest(Rgb color) noexcept {
  std::size_t best = 0;
  for (std::size_t i = 1; i < palette.size(); ++i)
    if (distance(color, palette[i]) < distance(color, palette[best])) best = i;
  return static_cast<Color>(best);
}

}  // namespace turbotoot::vga
