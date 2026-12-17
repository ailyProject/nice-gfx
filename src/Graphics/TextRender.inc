#include "../Core/Math.h"
#include <limits.h>

void NICE_GFX::setFont(const nice_gfx::MonoFont *font)
{
  _monoFont = font;
  decoderState = 0;
  decoderBuffer = 0;
}

size_t NICE_GFX::write(uint8_t utf8)
{
  if (_vpOoB || !_monoFont) return 1;
  const uint32_t code = _utf8 ? nice_gfx::utf8ScalarByte(utf8, decoderState, decoderBuffer) : utf8;
  if (!code || utf8 == '\r') return 1;
  const int32_t lineHeight = _monoFont->height * textsize;
  if (code == '\n') {
    cursor_x = 0;
    cursor_y += lineHeight;
  } else if (code >= 32 && code != 127) {
    const int16_t id = inlineGlyphId(code);
    if (id < 0) return 1;
    const int32_t advance = textAdvance(code, id);
    if (textwrapX && cursor_x + advance > width()) {
      cursor_x = 0;
      cursor_y += lineHeight;
    }
    if (textwrapY && cursor_y >= height()) cursor_y = 0;
    cursor_x += drawTextScalar(code, id, cursor_x, cursor_y);
  }
  return 1;
}

int16_t NICE_GFX::drawTextScalar(uint32_t code, int16_t id, int32_t x, int32_t y) {
  if (!id) return drawChar(nice_gfx::bmpOrReplacement(code), x, y);
  if (id < 0) return 0;
  const int16_t side = fontHeight();
  if (!_vpOoB && x <= INT32_MAX - side && y <= INT32_MAX - side) {
    WriteScope write(*this);
    if (textcolor != textbgcolor) fillRect(x, y, side, side, textbgcolor);
    inlineGlyphProvider->paint(*this, id, x, y, side);
  }
  return side;
}

// Displays stream an opaque unscaled glyph through one hardware window;
// clipped, transparent and Sprite targets consume the same horizontal runs.
// Size-optimized ESP32 builds otherwise outline the sampling/emit closures in
// this per-pixel hot path. Preserve integer sampling and clipping, with no
// fast-math or project-specific rendering shortcuts.
#if defined(__GNUC__) && !defined(__clang__)
__attribute__((optimize("O3")))
#endif
void NICE_GFX::renderTextGlyph(const nice_gfx::TextGlyph &glyph, int32_t x, int32_t y,
    uint32_t foreground, uint32_t background, uint8_t scale, bool opaque,
    uint16_t targetWidth, uint16_t targetHeight)
{
  if (_vpOoB || !scale || !glyph.width || !glyph.height || !glyph.data) return;
  const uint16_t glyphWidth = targetWidth ? targetWidth : glyph.width;
  const uint16_t glyphHeight = targetHeight ? targetHeight : glyph.height;
  const bool gray = glyph.encoding == nice_gfx::TextEncoding::Coverage4;
  const bool blendCoverage = _antialiasing && supportsTextCoverage();
  const bool resample = glyphWidth != glyph.width || glyphHeight != glyph.height;
  const uint16_t rasterWidth = blendCoverage ? uint16_t(glyphWidth * scale) : glyphWidth;
  const uint16_t rasterHeight = blendCoverage ? uint16_t(glyphHeight * scale) : glyphHeight;
  const uint8_t rasterScale = blendCoverage ? 1 : scale;
  const int64_t left = int64_t(x) + _xDatum, top = int64_t(y) + _yDatum;
  const int64_t right = left + uint32_t(glyphWidth) * scale;
  const int64_t bottom = top + uint32_t(glyphHeight) * scale;
  int32_t clipLeft,clipTop,clipRight,clipBottom;
  if (!textRenderClip(clipLeft,clipTop,clipRight,clipBottom) ||
      left >= clipRight || top >= clipBottom || right <= clipLeft || bottom <= clipTop) return;
  // Include partially visible enlarged pixels, then retain exact absolute
  // clipping in emit. Origin cancellation and scale arithmetic stay 64-bit.
  const int64_t visibleLeft=left>clipLeft?left:clipLeft, visibleTop=top>clipTop?top:clipTop;
  const int64_t visibleRight=right<clipRight?right:clipRight, visibleBottom=bottom<clipBottom?bottom:clipBottom;
  const nice_gfx::TextRasterClip rasterClip={
    uint16_t((visibleLeft-left)/rasterScale),uint16_t((visibleTop-top)/rasterScale),
    uint16_t((visibleRight-left+rasterScale-1)/rasterScale),uint16_t((visibleBottom-top+rasterScale-1)/rasterScale)};
  const bool cropped=rasterClip.left || rasterClip.top || rasterClip.right!=rasterWidth || rasterClip.bottom!=rasterHeight;
  WriteScope write(*this);
  if(blendCoverage&&gray&&uint32_t(glyphWidth)*scale==rasterWidth&&uint32_t(glyphHeight)*scale==rasterHeight&&
     textRenderGrayGlyph(glyph,rasterWidth,rasterHeight,left,top,rasterClip,uint16_t(foreground),uint16_t(background),opaque))return;
  const auto read = [](const uint8_t *address) { return uint8_t(pgm_read_byte(address)); };
  const bool stream = _panel && opaque && scale == 1 && !cropped;
  if (stream)
    setWindow(int32_t(left), int32_t(top), int32_t(right - 1), int32_t(bottom - 1));
  // A visible span can have an unrepresentable local coordinate when a large
  // origin cancels x/y. Render clipped absolute spans with a neutral origin;
  // restore the caller's origin even if the output strategy returns early.
  struct AbsoluteTextOrigin {
    int32_t &x, &y;
    const int32_t savedX, savedY;
    const bool active;
    AbsoluteTextOrigin(int32_t &dx, int32_t &dy, bool enabled)
      : x(dx), y(dy), savedX(dx), savedY(dy), active(enabled) {
      if (active) x = y = 0;
    }
    ~AbsoluteTextOrigin() { if (active) { x = savedX; y = savedY; } }
  } origin(_xDatum, _yDatum, !stream);
  uint16_t palette[16];
  if (blendCoverage && opaque) {
    palette[0] = uint16_t(background);
    palette[15] = uint16_t(foreground);
    if (gray) {
      for (uint8_t level = 1; level < 15; ++level)
        palette[level] = nice_gfx::textCoverageColor(uint16_t(foreground), uint16_t(background), level);
    } else {
      // Binary EPX combines four 0/15 samples, producing only 0,4,8,11,15,
      // including integer enlargement and nearest-neighbor fallback resizing.
      palette[4] = nice_gfx::textCoverageColor(uint16_t(foreground), uint16_t(background), 4);
      palette[8] = nice_gfx::textCoverageColor(uint16_t(foreground), uint16_t(background), 8);
      palette[11] = nice_gfx::textCoverageColor(uint16_t(foreground), uint16_t(background), 11);
    }
  }
  bool unavailable = false, failed = false;
  const auto emit = [&](uint32_t position, uint32_t length, uint8_t coverage) {
    if (failed) return;
    if (!blendCoverage) coverage = coverage >= 8 ? 15 : 0;
    const uint16_t color = blendCoverage && opaque ? palette[coverage] : uint16_t(coverage ? foreground : background);
    if (stream) {
      if (_runtimeStatus == nice_gfx::Status::Ok)
        _runtimeStatus = _panel->append(color, length);
      return;
    }
    if (!coverage && !opaque) return;
    while (length) {
      const uint32_t sx = position % rasterWidth, sy = position / rasterWidth;
      uint32_t width = rasterWidth - sx;
      if (width > length) width = length;
      const int64_t spanX = left + int64_t(sx) * rasterScale;
      const int64_t spanY = top + int64_t(sy) * rasterScale;
      const int64_t x0 = spanX < clipLeft ? clipLeft : spanX;
      const int64_t y0 = spanY < clipTop ? clipTop : spanY;
      const int64_t x1 = spanX + width * rasterScale > clipRight ? clipRight : spanX + width * rasterScale;
      const int64_t y1 = spanY + rasterScale > clipBottom ? clipBottom : spanY + rasterScale;
      if (x1 > x0 && y1 > y0) {
        if (textRenderSpan(int32_t(x0), int32_t(y0), int32_t(x1 - x0), int32_t(y1 - y0),
                           color, opaque ? 15 : coverage)) {
          // The target owns both the clipped span and its RGB565 underlay.
        } else if (opaque || coverage == 15) {
          fillRect(int32_t(x0), int32_t(y0), int32_t(x1 - x0), int32_t(y1 - y0), color);
        } else if (unavailable) {
          if (coverage >= 8) fillRect(int32_t(x0), int32_t(y0), int32_t(x1 - x0), int32_t(y1 - y0), foreground);
        } else {
          // Each enlarged pixel blends its own underlay. A gradient or rounded
          // UI background must not be replaced with a guessed flat color.
          for (int32_t py = int32_t(y0); py < int32_t(y1) && !failed && !unavailable; ++py) {
            for (int32_t px = int32_t(x0); px < int32_t(x1); ++px) {
              const uint16_t underlay = readPixel(px, py);
              if (_panel && _runtimeStatus != nice_gfx::Status::Ok) {
                if (_runtimeStatus == nice_gfx::Status::Unsupported) {
                  // Write-only panels cannot blend transparent text. Retain a
                  // crisp 1bpp silhouette; explicit fg/bg enables AA instead.
                  unavailable = true;
                  if (coverage >= 8) fillRect(int32_t(x0), int32_t(y0), int32_t(x1 - x0), int32_t(y1 - y0), foreground);
                } else failed = true;
                break;
              }
              drawPixel(px, py, nice_gfx::textCoverageColor(uint16_t(foreground), underlay, coverage));
            }
          }
        }
      }
      position += width;
      length -= width;
    }
  };
  // Clipped native NoAA masks retain their packed-byte/nibble scanner. The
  // reconstruction sampler's neighbor/bounds machinery is only needed for
  // antialiasing or a fallback with different source dimensions.
  if (!blendCoverage && cropped && !resample) {
    if (gray) nice_gfx::textCoverageRuns(glyph,glyphWidth,glyphHeight,read,emit,&rasterClip,true);
    else nice_gfx::textRuns(glyph,read,[&](uint32_t position,uint32_t length,bool ink){emit(position,length,ink?15:0);},&rasterClip);
  }
  else if (blendCoverage || cropped) nice_gfx::textRasterRuns(glyph, rasterWidth, rasterHeight, blendCoverage, read, emit, glyphWidth, glyphHeight,cropped?&rasterClip:nullptr);
  else if (gray || resample) nice_gfx::textCoverageRuns(glyph, glyphWidth, glyphHeight, read, emit);
  else nice_gfx::textRuns(glyph, read, [&](uint32_t position, uint32_t length, bool ink) {
    emit(position, length, ink ? 15 : 0);
  });
}

// UTF-8 decoding belongs to write/drawString; drawChar receives a code point.
int16_t NICE_GFX::drawChar(uint16_t uniCode, int32_t x, int32_t y)
{
  if (!_monoFont) return 0;
  const nice_gfx::MonoFont *mono = _monoFont;
  if (const nice_gfx::MonoFont *fallback = nice_gfx::detail::monoFallback(*mono, uniCode)) {
    // A fitted fallback matches the primary CJK cell and keeps its line height.
    const int32_t cell = nice_gfx::detail::monoFallbackCell(*mono);
    const int32_t width = cell * textsize, lineHeight = mono->height * textsize;
    const int32_t top = ((mono->height - cell) / 2) * textsize;
    if (y > INT32_MAX - lineHeight) return width;
    const bool opaque = textcolor != textbgcolor;
    if (opaque && top) fillRect(x, y, width, top, textbgcolor);
    const int32_t bottom = lineHeight - width - top;
    if (opaque && bottom) fillRect(x, y + top + width, width, bottom, textbgcolor);
    const uint8_t *data = nice_gfx::detail::monoGlyphExact(*fallback, uniCode);
    const nice_gfx::TextGlyph image = {data, fallback->width, fallback->height,
      nice_gfx::detail::monoStride(*fallback), fallback->bitsPerPixel == 4 ?
      nice_gfx::TextEncoding::Coverage4 : nice_gfx::TextEncoding::Rows};
    renderTextGlyph(image, x, y + top, textcolor, textbgcolor, textsize, opaque, cell, cell);
    return width;
  }
  const uint8_t *data = nice_gfx::detail::monoGlyph(*mono, uniCode);
  if (!data) return 0;
  const nice_gfx::TextGlyph image = {data, mono->width, mono->height,
    nice_gfx::detail::monoStride(*mono), mono->bitsPerPixel == 4 ?
    nice_gfx::TextEncoding::Coverage4 : nice_gfx::TextEncoding::Rows};
  const int32_t cell=nice_gfx::detail::monoCellWidth(*mono,uniCode);
  if(cell<mono->width){
    // Reuse the centered original bitmap without copying, resampling or changing
    // the generic raster descriptor. The temporary clip also protects opaque neighbors.
    const int32_t offset=(mono->width-cell)/2;
    const int64_t left=int64_t(x)+_xDatum,right=left+cell*textsize,glyphLeft=left-offset*textsize;
    const int32_t savedLeft=_vpX,savedRight=_vpW,savedDatum=_xDatum;
    if(left<_vpW&&right>_vpX&&glyphLeft>=INT32_MIN&&glyphLeft<=INT32_MAX){
      _vpX=int32_t(std::max<int64_t>(_vpX,left));_vpW=int32_t(std::min<int64_t>(_vpW,right));_xDatum=0;
      renderTextGlyph(image,int32_t(glyphLeft),y,textcolor,textbgcolor,textsize,textcolor!=textbgcolor);
      _vpX=savedLeft;_vpW=savedRight;_xDatum=savedDatum;
    }
  }else renderTextGlyph(image, x, y, textcolor, textbgcolor, textsize, textcolor != textbgcolor);
  return nice_gfx::detail::monoAdvance(*mono,uniCode) * textsize;
}

#if NICE_GFX_NATIVE_IDF
int16_t NICE_GFX::drawString(const std::string &string, int32_t x, int32_t y)
#else
int16_t NICE_GFX::drawString(const String &string, int32_t x, int32_t y)
#endif
{ return drawString(string.c_str(), x, y); }

int16_t NICE_GFX::drawString(const char *text, int32_t x, int32_t y) {
  if (!text || !_monoFont) return 0;

  // Each group of three datums selects the same vertical anchor. A left
  // aligned label without padding can be painted in one pass.
  const uint8_t anchor = textdatum <= R_BASELINE ? textdatum : TL_DATUM;
  const unsigned column = anchor % 3;
  const int32_t height = fontHeight();
  const int32_t offsets[] = {0, height / 2, height, _monoFont->baseline * textsize};
  const int64_t top = int64_t(y) - offsets[anchor / 3];
  if (top < INT32_MIN || _vpOoB) return textWidth(text);
  const bool erase = padX && textcolor != textbgcolor;
  const int32_t width = column || erase ? textWidth(text) : 0;
  const int64_t left = int64_t(x) - (column == 2 ? width : column == 1 ? width / 2 : 0);

  WriteScope batch(*this);
  int64_t pen = left;
  while (*text) {
    const auto scalar = nice_gfx::nextTextScalar(text, _utf8);
    const int16_t glyph = inlineGlyphId(scalar);
    if (pen < INT32_MIN || pen > INT32_MAX)
      pen += textAdvance(scalar, glyph);
    else
      pen += drawTextScalar(scalar, glyph, int32_t(pen), int32_t(top));
  }

  if (erase && padX > width) {
    // Centered labels clear equal margins. Right-aligned labels stop at x=0.
    const int32_t space = padX - width;
    const int32_t margin = column == 1 ? space / 2 : space;
    const int64_t start = column == 2 ? std::max<int64_t>(0, left - margin) : left - margin;
    if (column && start >= INT32_MIN && start < left)
      fillRect(int32_t(start), int32_t(top), int32_t(left - start), height, textbgcolor);
    if (column != 2 && margin && left + width <= INT32_MAX)
      fillRect(int32_t(left + width), int32_t(top), margin, height, textbgcolor);
  }
  return int16_t(std::min<int64_t>(pen - left, INT16_MAX));
}

int16_t NICE_GFX::drawNumber(long value, int32_t x, int32_t y) {
  char decimal[3 * sizeof(long) + 2];
  return drawString(niceGfxLongToString(value, decimal, 10), x, y);
}

int16_t NICE_GFX::drawFloat(float value, uint8_t precision, int32_t x, int32_t y) {
  if (!nice_gfx::detail::finiteValue(value)) return drawString("...", x, y);

  // Round once at the requested decimal place. A value exactly half a
  // unit below zero historically prints as zero without a minus sign.
  const unsigned places = std::min<unsigned>(precision, 7);
  float halfUnit = 0.5f;
  for (unsigned n = places; n; --n) halfUnit /= 10.0f;
  const float rounded = value < -halfUnit ? value - halfUnit : value + halfUnit;
  if (!places) {
    // The positive limit itself is not representable as a signed long.
    const float limit = -float(LONG_MIN);
    if (rounded < -limit || rounded >= limit) return drawString("...", x, y);
    return drawNumber(long(rounded), x, y);
  }

  const float magnitude = fabsf(rounded);
  if (magnitude >= 2147483648.0f) return drawString("...", x, y);
  const long whole = long(magnitude);
  // At most ten whole digits, a sign, a decimal point and a trailing zero.
  char decimal[14];
  decimal[0] = '-';
  char *digits = decimal + (rounded < 0);
  niceGfxLongToString(whole, digits, 10);
  const unsigned length = unsigned(strlen(digits));
  // Preserve the eight-digit display budget and always show at least ".0".
  const unsigned count = length >= 8 ? 1 : std::min<unsigned>(places, 8 - length);
  digits[length] = '.';
  float remainder = magnitude - float(whole);
  for (unsigned n = 0; n < count; ++n) {
    const float scaled = remainder * 10.0f;
    const unsigned digit = unsigned(scaled);
    digits[length + 1 + n] = char('0' + digit);
    remainder = scaled - digit;
  }
  digits[length + 1 + count] = '\0';
  return drawString(decimal, x, y);
}
