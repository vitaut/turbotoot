#pragma once

#include "core/image.h"

// The turbotoot logo: a trumpeting elephant on a blue screen, as pixel art.
namespace turbotoot::logo {

// The size of the logo in its own pixels.
inline constexpr int width = 35;
inline constexpr int height = 20;

// Returns the logo with every pixel enlarged to `scale` x `scale` pixels.
image::Image picture(int scale = 1);

}  // namespace turbotoot::logo
