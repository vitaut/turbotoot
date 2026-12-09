#include "core/vga.hpp"

namespace turbotoot::vga {

Color nearest(Rgb color) noexcept {
  Color best = Black;
  long bestDistance = -1;
  for (std::size_t i = 0; i < palette.size(); ++i) {
    const Rgb& p = palette[i];
    const long redMean = (long(color.r) + p.r) / 2;
    const long dr = long(color.r) - p.r, dg = long(color.g) - p.g, db = long(color.b) - p.b;
    const long distance =
        (((512 + redMean) * dr * dr) >> 8) + 4 * dg * dg + (((767 - redMean) * db * db) >> 8);
    if (bestDistance < 0 || distance < bestDistance) {
      best = static_cast<Color>(i);
      bestDistance = distance;
    }
  }
  return best;
}

}  // namespace turbotoot::vga
