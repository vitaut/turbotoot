#include "ui/theme.h"

#include <vector>

// Turbo Vision's drop shadow colour. It has external linkage but is not
// declared in any public header, just like in the original Turbo Vision.
extern TColorAttr shadowAttr;

namespace turbotoot::ui {
namespace {

ColorMode currentMode = ColorMode::Vga;

constexpr char classicPalette[] = cpAppColor;
constexpr std::size_t paletteSize = sizeof(classicPalette) - 1;

std::uint8_t paletteEntry(std::size_t index) {
  // A solid blue desktop instead of Turbo Vision's dotted gray one.
  if (index == 1) return colors::desktop;
  return static_cast<std::uint8_t>(static_cast<unsigned char>(classicPalette[index - 1]));
}

TColorRGB rgb(vga::Color color) {
  const vga::Rgb& c = vga::palette[color];
  return TColorRGB(c.r, c.g, c.b);
}

}  // namespace

void setColorMode(ColorMode mode) {
  currentMode = mode;
  refreshPalette();
}

ColorMode colorMode() { return currentMode; }

TColorAttr attr(vga::Color foreground, vga::Color background) {
  if (currentMode == ColorMode::Terminal)
    return TColorAttr(TColorBIOS(foreground), TColorBIOS(background));
  return TColorAttr(rgb(foreground), rgb(background));
}

TColorAttr paletteAttr(vga::Index foreground, vga::Index background) {
  if (currentMode == ColorMode::Terminal)
    return attr(vga::Color(vga::nearest(vga::palette256[foreground])),
                vga::Color(vga::nearest(vga::palette256[background])));
  auto rgb = [](vga::Index index) {
    const vga::Rgb& c = vga::palette256[index];
    return TColorRGB(c.r, c.g, c.b);
  };
  return TColorAttr(rgb(foreground), rgb(background));
}

TColorAttr attr(std::uint8_t bios) {
  return attr(vga::Color(bios & 0x0F), vga::Color(bios >> 4));
}

TPalette& applicationPalette() {
  static TPalette palette = [] {
    std::vector<TColorAttr> entries;
    for (std::size_t i = 1; i <= paletteSize; ++i) entries.push_back(attr(paletteEntry(i)));
    return TPalette(entries.data(), static_cast<ushort>(entries.size()));
  }();
  return palette;
}

void refreshPalette() {
  TPalette& palette = applicationPalette();
  for (std::size_t i = 1; i <= paletteSize; ++i) palette[int(i)] = attr(paletteEntry(i));
  shadowAttr = attr(vga::DarkGray, vga::Black);
}

TColorAttr schemeColor(const WindowScheme& scheme, uchar index) {
  if (index == 0 || index > scheme.size()) return TView::errorAttr;
  return attr(scheme[index - 1]);
}

ThemedWindow::ThemedWindow(const TRect& bounds, TStringView aTitle, short aNumber,
                           const WindowScheme& scheme)
    : TWindowInit(&TWindow::initFrame), TWindow(bounds, aTitle, aNumber), scheme_(scheme) {}

TColorAttr ThemedWindow::mapColor(uchar index) { return schemeColor(scheme_, index); }

}  // namespace turbotoot::ui
