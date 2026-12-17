#include "IconRows.h"
#include "../Fonts/Text.h"

// Icons and text consume the same coverage reconstruction and target sink.
// The descriptor keeps row padding explicit and never allocates a framebuffer.
static bool gfxIconGlyph(const nice_gfx::MonoIcon &icon, uint8_t scale,
                         nice_gfx::TextGlyph &glyph) {
  const bool gray = icon.bitsPerPixel == 4;
  const uint16_t stride = gray ? (icon.width + 1) / 2 : (icon.width + 7) / 8;
  if (!scale || scale > 8 || !nice_gfx::detail::validIcon(icon)) return false;
  glyph = {icon.bitmap, icon.width, icon.height, stride,
           gray ? nice_gfx::TextEncoding::Coverage4 : nice_gfx::TextEncoding::Rows};
  return true;
}

void NICE_GFX::drawIcon(int32_t x, int32_t y, const nice_gfx::MonoIcon &icon,
                        uint16_t color, uint8_t scale) {
#if NICE_GFX_ENABLE_ICON_RLE
  if (nice_gfx::detail::packedIcon(icon))
    return drawPackedIcon(x, y, icon, color, color, scale, false);
#endif

  nice_gfx::TextGlyph glyph;
  if (!gfxIconGlyph(icon, scale, glyph)) { _runtimeStatus = nice_gfx::Status::InvalidArgument; return; }
  renderTextGlyph(glyph, x, y, color, color, scale, false);
}

void NICE_GFX::drawIcon(int32_t x, int32_t y, const nice_gfx::MonoIcon &icon,
                        uint16_t foreground, uint16_t background, uint8_t scale) {
#if NICE_GFX_ENABLE_ICON_RLE
  if (nice_gfx::detail::packedIcon(icon))
    return drawPackedIcon(x, y, icon, foreground, background, scale, true);
#endif

  nice_gfx::TextGlyph glyph;
  if (!gfxIconGlyph(icon, scale, glyph)) { _runtimeStatus = nice_gfx::Status::InvalidArgument; return; }
  renderTextGlyph(glyph, x, y, foreground, background, scale, true);
}


#if NICE_GFX_ENABLE_ICON_RLE
// Only rows intersecting the tile are decoded. When enlarged, preserve the
// adjacent source rows so bilinear sampling is identical across tile edges.
void NICE_GFX::drawPackedIcon(int32_t x, int32_t y, const nice_gfx::MonoIcon &icon,
                              uint16_t ink, uint16_t bg, uint8_t scale, bool opaque) {
  using namespace nice_gfx;
  const int limit = icon.bitsPerPixel == IconOutline4 ? 256 : 128;
  if ((icon.bitsPerPixel == IconOutline4 && !detail::validIconOutline(icon)) ||
      !icon.bitmap || !icon.width || !icon.height || icon.width > limit ||
      icon.height > limit || !scale || scale > 8) {
    _runtimeStatus = Status::InvalidArgument;
    return;
  }

  int32_t l, t, r, b;
  if (!textRenderClip(l, t, r, b) || int64_t(x) + _xDatum >= r ||
      int64_t(x) + _xDatum + icon.width * scale <= l) return;

  const uint16_t pitch = (icon.width + 1) / 2;
  if (icon.bitsPerPixel == IconOutline4 && scale == 1) {
    const int64_t top = int64_t(y) + _yDatum;
    if (top >= b || top + icon.height <= t) return;
    const int first = top < t ? int(t - top) : 0;
    const int last = top + icon.height > b ? int(b - top) : icon.height;

    detail::iconOutlineRows(icon, first, last, [&](int line, const uint8_t *row) {
      const TextGlyph band{row, icon.width, 1, pitch, TextEncoding::Coverage4};
      if (int64_t(y) + line <= INT32_MAX) renderTextGlyph(band, x, y + line, ink, bg, 1, opaque);
    });
    return;
  }

  drawScaledIconRows(x, y, icon, ink, bg, scale, opaque, t, b);
}

// Keep the resampling buffer out of the contour scan converter's stack frame.
#if defined(__GNUC__)
__attribute__((noinline))
#endif
void NICE_GFX::drawScaledIconRows(int32_t x, int32_t y, const nice_gfx::MonoIcon &icon,
                                  uint16_t ink, uint16_t bg, uint8_t scale, bool opaque,
                                  int32_t t, int32_t b) {
  using namespace nice_gfx;
  const uint16_t pitch = (icon.width + 1) / 2;
  uint8_t rows[3 * 128];
  const bool sampleNeighbors = scale > 1 && _antialiasing && supportsTextCoverage();
  const int32_t savedTop = _vpY, savedBottom = _vpH;
  for (int row = 0; row < icon.height; ++row) {
    const int64_t top = int64_t(y) + row * scale + _yDatum;
    if (top >= b) break;
    if (top + scale <= t) continue;

    const int first = row - int(sampleNeighbors && row > 0);
    const int last = row + int(sampleNeighbors && row + 1 < icon.height);
    for (int i = first; i <= last; ++i) {
      if (!detail::decodeIconRow(icon, i, rows + (i - first) * pitch)) {
        _runtimeStatus = Status::InvalidArgument;
        return;
      }
    }

    const int64_t originY = int64_t(y) + first * scale;
    if (originY > INT32_MAX) break;
    const TextGlyph band{rows, icon.width, uint16_t(last - first + 1), pitch, TextEncoding::Coverage4};
    if (sampleNeighbors) {
      _vpY = top > t ? int32_t(top) : t;
      _vpH = top + scale < b ? int32_t(top + scale) : b;
    }
    renderTextGlyph(band, x, int32_t(originY), ink, bg, scale, opaque);
    _vpY = savedTop;
    _vpH = savedBottom;
  }
}
#endif
