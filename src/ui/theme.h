#pragma once

#include <array>
#include <cstdint>

#include "core/vga.h"
#include "ui/tv.h"

// Colours are written as classic BIOS text attributes (background in the high
// nibble, foreground in the low one) and turned into Turbo Vision attributes
// here, so the whole look can switch between exact VGA RGB values and the
// terminal's own 16 colours.
namespace turbotoot::ui {

enum class ColorMode {
  Vga,       // Exact IBM VGA colours, downsampled by Turbo Vision if needed.
  Terminal,  // The terminal's ANSI palette, for themes that already look right.
};

void setColorMode(ColorMode mode);
ColorMode colorMode();

TColorAttr attr(std::uint8_t bios);
TColorAttr attr(vga::Color foreground, vga::Color background);
// Colours of vga::palette256, for pictures. In ColorMode::Terminal only the
// first 16 can be shown.
TColorAttr paletteAttr(vga::Index foreground, vga::Index background);

// Turbo Vision's classic application palette in the current colour mode.
TPalette& applicationPalette();

// Rebuilds palette-derived colours after the colour mode changed.
void refreshPalette();

// Window palettes laid out like TDialog's, so that standard controls placed
// in turbotoot's own windows find the colours they expect.
using WindowScheme = std::array<std::uint8_t, 32>;

inline constexpr WindowScheme blueWindow = {
    0x17, 0x1F, 0x1A, 0x71, 0x71, 0x1E, 0x17, 0x1F,  // Frame, scroll bar, static text, label.
    0x1E, 0x20, 0x2B, 0x2F, 0x28, 0x2E, 0x10, 0x30,  // Label, button, cluster.
    0x3F, 0x3E, 0x70, 0x2F, 0x7A, 0x20, 0x12, 0x31,  // Cluster, input line, history.
    0x31, 0x1F, 0x5F, 0x71, 0x17, 0x13, 0x38, 0x17,  // History, list viewer, info pane.
};

inline constexpr WindowScheme helpWindow = {
    0x37, 0x3F, 0x3A, 0x13, 0x13, 0x30, 0x3E, 0x1E,  // Frame, scroll bar, text, keyword.
    0x1E, 0x20, 0x2B, 0x2F, 0x28, 0x2E, 0x30, 0x30,
    0x3F, 0x3E, 0x70, 0x2F, 0x7A, 0x20, 0x32, 0x31,
    0x31, 0x30, 0x2F, 0x3E, 0x31, 0x13, 0x38, 0x30,
};

TColorAttr schemeColor(const WindowScheme& scheme, uchar index);

// A window drawn with one of the schemes above.
class ThemedWindow : public TWindow {
 public:
  ThemedWindow(const TRect& bounds, TStringView aTitle, short aNumber,
               const WindowScheme& scheme = blueWindow);

  TColorAttr mapColor(uchar index) override;

 private:
  const WindowScheme& scheme_;
};

// Colours of turbotoot's own views.
namespace colors {

inline constexpr std::uint8_t desktop = 0x17;
inline constexpr std::uint8_t bannerLine = 0x1F;
inline constexpr std::uint8_t bannerTitle = 0x1E;
inline constexpr std::uint8_t bannerInfo = 0x30;
inline constexpr std::uint8_t bannerError = 0x4F;

// Timeline, on the blue window background.
inline constexpr std::uint8_t text = 0x1F;
inline constexpr std::uint8_t dim = 0x17;
inline constexpr std::uint8_t handle = 0x1B;
inline constexpr std::uint8_t time = 0x17;
inline constexpr std::uint8_t counter = 0x1E;
inline constexpr std::uint8_t boosted = 0x1A;
inline constexpr std::uint8_t favourited = 0x1C;
inline constexpr std::uint8_t bookmarked = 0x1B;
inline constexpr std::uint8_t mention = 0x1B;
inline constexpr std::uint8_t hashtag = 0x1A;
inline constexpr std::uint8_t link = 0x13;
inline constexpr std::uint8_t emphasis = 0x1F;
inline constexpr std::uint8_t code = 0x1E;
inline constexpr std::uint8_t emoji = 0x1D;
inline constexpr std::uint8_t spoiler = 0x1C;
inline constexpr std::uint8_t notice = 0x1E;
inline constexpr std::uint8_t separator = 0x17;
inline constexpr std::uint8_t pollBar = 0x1B;
inline constexpr std::uint8_t error = 0x1C;
inline constexpr std::uint8_t selectedHandle = 0x5B;
inline constexpr std::uint8_t selectedTime = 0x5F;
inline constexpr std::uint8_t inactiveHandle = 0x71;
inline constexpr std::uint8_t inactiveTime = 0x70;
inline constexpr vga::Color windowBackground = vga::Blue;

// Composer.
inline constexpr std::uint8_t composerBox = 0x1F;
inline constexpr std::uint8_t composerLabel = 0x17;
inline constexpr std::uint8_t composerValue = 0x1B;
inline constexpr std::uint8_t counterOk = 0x1F;
inline constexpr std::uint8_t counterOver = 0x4F;
inline constexpr std::uint8_t placeholder = 0x17;

// Emoji picker, a black panel inside a gray dialog.
inline constexpr std::uint8_t panel = 0x07;
inline constexpr std::uint8_t panelFrame = 0x08;
inline constexpr std::uint8_t panelSelected = 0x30;
inline constexpr std::uint8_t panelTitle = 0x0E;
inline constexpr std::uint8_t panelPlaceholder = 0x08;
inline constexpr vga::Color panelBackground = vga::Black;
inline constexpr vga::Color panelSelection = vga::Cyan;

}  // namespace colors
}  // namespace turbotoot::ui
