#include "../Core/Math.h"

void NICE_GFX::setFont(const nice_gfx::MonoFont *font)
{
  _monoFont = font;
  decoderState = 0;
  decoderBuffer = 0;
}

size_t NICE_GFX::write(uint8_t utf8)
{
  if (_vpOoB || !_monoFont) return 1;
  const uint16_t code = decodeUTF8(utf8);
  if (!code || utf8 == '\r') return 1;
  const int32_t lineHeight = _monoFont->height * textsize;
  if (code == '\n') {
    cursor_x = 0;
    cursor_y += lineHeight;
  } else if (code >= 32 && code != 127) {
    const int32_t advance = nice_gfx::detail::monoAdvance(*_monoFont, code, textsize) * textsize;
    if (textwrapX && cursor_x + advance > width()) {
      cursor_x = 0;
      cursor_y += lineHeight;
    }
    if (textwrapY && cursor_y >= height()) cursor_y = 0;
    cursor_x += drawChar(code, cursor_x, cursor_y);
  }
  return 1;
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
    uint16_t targetWidth, uint16_t targetHeight, const FilledCell *cell)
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
      if (cell && coverage < 15) {
        const int64_t edge = spanX < cell->left ? cell->left : cell->right;
        if (spanX < edge && spanX + int64_t(width) * rasterScale > edge)
          width = uint32_t((edge - spanX) / rasterScale);
      }
      const int64_t x0 = spanX < clipLeft ? clipLeft : spanX;
      const int64_t y0 = spanY < clipTop ? clipTop : spanY;
      const int64_t x1 = spanX + width * rasterScale > clipRight ? clipRight : spanX + width * rasterScale;
      const int64_t y1 = spanY + rasterScale > clipBottom ? clipBottom : spanY + rasterScale;
      if (x1 > x0 && y1 > y0) {
        if (cell && coverage < 15 && x0 >= cell->left && x1 <= cell->right) {
          fillRect(int32_t(x0), int32_t(y0), int32_t(x1 - x0), int32_t(y1 - y0), cell->colors[coverage]);
        } else if (textRenderSpan(int32_t(x0), int32_t(y0), int32_t(x1 - x0), int32_t(y1 - y0),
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
  const nice_gfx::MonoFont *fallback = nice_gfx::detail::monoFallback(*mono, uniCode);

  if (fallback && !fallback->outline) {
    // Nearest-neighbor resampling to the primary font's square em keeps CJK
    // text the same height at every integer scale, including small fonts.
    const uint8_t *data = nice_gfx::detail::monoGlyphExact(*fallback, uniCode);
    const nice_gfx::TextGlyph image = {data, fallback->width, fallback->height,
      nice_gfx::detail::monoStride(*fallback), fallback->bitsPerPixel == 4 ?
      nice_gfx::TextEncoding::Coverage4 : nice_gfx::TextEncoding::Rows};
    renderTextGlyph(image, x, y, textcolor, textbgcolor, textsize, textcolor != textbgcolor,
                    mono->height, mono->height);
    return mono->height * textsize;
  }

  if (fallback) mono = fallback;

  if (mono->outline) {
    const uint8_t *entry = nice_gfx::detail::monoGlyph(*mono, uniCode);
    if (!entry) return 0;

    const int px = mono->width;
    const int advance = nice_gfx::detail::outlineAdvance(mono->bitmap, entry, px, textsize) * textsize;
    const int64_t origin = int64_t(x) + nice_gfx::detail::outlineLeft(mono->bitmap, px) * textsize;
    const uint16_t width = uint16_t(nice_gfx::detail::outlineWidth(mono->bitmap, px));
    int32_t l, t, r, b;
    if (!textRenderClip(l, t, r, b) || origin < INT32_MIN || origin > INT32_MAX ||
        origin + _xDatum >= r || origin + _xDatum + width * textsize <= l) return advance;

    if (int64_t(y) + _yDatum >= b || int64_t(y) + _yDatum + mono->height * textsize <= t) return advance;

    FilledCell cell;
    const bool known = _panel && textcolor != textbgcolor && _antialiasing;
    if (known) {
      cell.left = int64_t(x) + _xDatum;
      cell.right = cell.left + advance;
      for (uint8_t level = 0; level < 16; ++level)
        cell.colors[level] = nice_gfx::textCoverageColor(textcolor, textbgcolor, level);
    }

    const int64_t top = int64_t(y) + _yDatum;
    const int left = nice_gfx::detail::outlineLeft(mono->bitmap, px);
    const int first = top < t ? int((t - top) / textsize) : 0;
    const int last = top + mono->height * textsize > b ? int((b - top + textsize - 1) / textsize) : mono->height;
    bool stream = false;

    // One opaque window is safe only if no overhanging ink needs the
    // neighbouring background. Keep the original path for clipped cells.
    if (known && textsize == 1 && advance > 0 && cell.left >= l && cell.right <= r &&
        first == 0 && last == mono->height && _panel->windowAlignmentX() == 1 &&
        _panel->windowAlignmentY() == 1 && advance - left <= width && supportsTextCoverage()) {
      const nice_gfx::detail::OutlineBounds bounds(mono->bitmap, entry);
      const int xo = nice_gfx::detail::outlineByte(mono->bitmap + 3);
      const int em = nice_gfx::detail::outlineByte(mono->bitmap + 2);
      stream = bounds.empty() || (bounds.x0 >= xo && (bounds.x1 - xo) * px <= advance * em);
    }

    if (stream) {
      beginPanelWrite();
      setWindow(int32_t(cell.left), int32_t(top), int32_t(cell.right - 1), int32_t(top + mono->height - 1));
    } else if (textcolor != textbgcolor) {
      fillRect(x, y, advance, mono->height * textsize, textbgcolor);
    }

    auto emit = [&](int line, const uint8_t *row) {
      if (stream) {
        int start = 0;
        uint8_t level = 0;
        for (int col = 0; col < advance; ++col) {
          const int sx = col - left;
          const uint8_t next = row ? (row[sx / 2] >> ((sx & 1) ? 0 : 4)) & 15 : 0;
          if (next == level) continue;
          if (col != start && _runtimeStatus == nice_gfx::Status::Ok)
            _runtimeStatus = _panel->append(cell.colors[level], col - start);
          level = next;
          start = col;
        }
        if (_runtimeStatus == nice_gfx::Status::Ok)
          _runtimeStatus = _panel->append(cell.colors[level], advance - start);
        return;
      }

      if (!row) return;
      const int64_t yy = int64_t(y) + line * textsize;
      if (yy > INT32_MAX) return;
      const nice_gfx::TextGlyph image = {row, width, 1, uint16_t((width + 1) / 2), nice_gfx::TextEncoding::Coverage4};
      renderTextGlyph(image, int32_t(origin), int32_t(yy), textcolor, textcolor, textsize,
                      false, 0, 0, known ? &cell : nullptr);
    };

    auto *cache = acquireGlyphCache();
    const auto mask = cache ? cache->resolve(*mono, entry) : nice_gfx::OutlineGlyphCache::Mask{};

    // Small clipped tiles cost less to scan directly than to build an index.
    if (!mask.data && mono->outlineRows && last - first >= 16) {
      mono->outlineRows(mono->bitmap, entry, px, first, last,
        [](void *context, int line, const uint8_t *row) {
          (*static_cast<decltype(emit) *>(context))(line, row);
        }, &emit);
    } else {
      uint8_t row[nice_gfx::detail::outlineRowBytes];

      for (int line = first; line < last; ++line) {
        if (mask.data) {
          if (line < mask.top || line >= mask.top + mask.rows) {
            if (stream) emit(line, nullptr);
            continue;
          }
          memset(row, 0, (width + 1) / 2);
          memcpy(row + mask.xByte, mask.data + (line - mask.top) * mask.pitch, mask.pitch);
          emit(line, row);
        } else {
          emit(line, mono->outline(mono->bitmap, entry, px, line, row) ? row : nullptr);
        }
      }
    }

    if (stream) endPanelWrite();
    return advance;
  }
  const uint8_t *data = nice_gfx::detail::monoGlyph(*mono, uniCode);
  if (!data) return 0;
  const nice_gfx::TextGlyph image = {data, mono->width, mono->height,
    nice_gfx::detail::monoStride(*mono), mono->bitsPerPixel == 4 ?
    nice_gfx::TextEncoding::Coverage4 : nice_gfx::TextEncoding::Rows};
  if((mono->asciiMetrics||(mono->compactPunctuation&nice_gfx::MonoHalfAscii))&&uniCode>=32&&uniCode<=126){
    // Reuse the centered original bitmap without copying, resampling or changing
    // the generic raster descriptor. The temporary clip also protects opaque neighbors.
    const int32_t cell=nice_gfx::detail::monoAdvance(*mono,uniCode);
    const int32_t offset=mono->asciiMetrics?-int8_t(pgm_read_byte(&mono->asciiMetrics[uniCode-32].offset)):(mono->width-cell)/2;
    if(mono->asciiMetrics&&textcolor!=textbgcolor)fillRect(x,y,cell*textsize,mono->height*textsize,textbgcolor);
    const int64_t left=int64_t(x)+_xDatum,right=left+cell*textsize,glyphLeft=left-offset*textsize;
    const int32_t savedLeft=_vpX,savedRight=_vpW,savedDatum=_xDatum;
    if(left<_vpW&&right>_vpX&&glyphLeft>=INT32_MIN&&glyphLeft<=INT32_MAX){
      _vpX=int32_t(std::max<int64_t>(_vpX,left));_vpW=int32_t(std::min<int64_t>(_vpW,right));_xDatum=0;
      renderTextGlyph(image,int32_t(glyphLeft),y,textcolor,textbgcolor,textsize,textcolor!=textbgcolor);
      _vpX=savedLeft;_vpW=savedRight;_xDatum=savedDatum;
    }
  }else renderTextGlyph(image, x + mono->xOffset * textsize, y, textcolor, textbgcolor, textsize, textcolor != textbgcolor);
  return nice_gfx::detail::monoAdvance(*mono,uniCode) * textsize;
}

#if NICE_GFX_STD_TEXT
int16_t NICE_GFX::drawString(const std::string &string, int32_t x, int32_t y)
#else
int16_t NICE_GFX::drawString(const String &string, int32_t x, int32_t y)
#endif
{ return drawString(string.c_str(), x, y); }

int16_t NICE_GFX::drawString(const char *string, int32_t poX, int32_t poY)
{
  if (!string || !_monoFont) return 0;
  int16_t sumX = 0;
  uint8_t padding = 1;
  const int32_t baseline = _monoFont->baseline * textsize;
  const uint16_t cwidth = textWidth(string), cheight = fontHeight();
  if (textdatum || padX) {

    switch(textdatum) {
      case TC_DATUM:
        poX -= cwidth/2;
        padding += 1;
        break;
      case TR_DATUM:
        poX -= cwidth;
        padding += 2;
        break;
      case ML_DATUM:
        poY -= cheight/2;
        //padding += 0;
        break;
      case MC_DATUM:
        poX -= cwidth/2;
        poY -= cheight/2;
        padding += 1;
        break;
      case MR_DATUM:
        poX -= cwidth;
        poY -= cheight/2;
        padding += 2;
        break;
      case BL_DATUM:
        poY -= cheight;
        //padding += 0;
        break;
      case BC_DATUM:
        poX -= cwidth/2;
        poY -= cheight;
        padding += 1;
        break;
      case BR_DATUM:
        poX -= cwidth;
        poY -= cheight;
        padding += 2;
        break;
      case L_BASELINE:
        poY -= baseline;
        //padding += 0;
        break;
      case C_BASELINE:
        poX -= cwidth/2;
        poY -= baseline;
        padding += 1;
        break;
      case R_BASELINE:
        poX -= cwidth;
        poY -= baseline;
        padding += 2;
        break;
    }
  }
  const uint16_t length = strlen(string);
  uint16_t n = 0;
  while (n < length) {
    const uint16_t code = decodeUTF8((uint8_t *)string, &n, length - n);
    sumX += drawChar(code, poX + sumX, poY);
  }
  if (padX > cwidth && textcolor != textbgcolor) {
    int32_t edge = poX + cwidth;
    switch (padding) {
      case 1: fillRect(edge, poY, padX - cwidth, cheight, textbgcolor); break;
      case 2:
        fillRect(edge, poY, (padX - cwidth) >> 1, cheight, textbgcolor);
        fillRect(poX - ((padX - cwidth) >> 1), poY, (padX - cwidth) >> 1, cheight, textbgcolor);
        break;
      case 3:
        if (edge > padX) edge = padX;
        fillRect(poX + cwidth - edge, poY, edge - cwidth, cheight, textbgcolor);
        break;
    }
  }
  return sumX;
}

int16_t NICE_GFX::drawNumber(long value, int32_t x, int32_t y)
{
  char str[3 * sizeof(long) + 3];
  niceGfxLongToString(value, str, 10);
  return drawString(str, x, y);
}

int16_t NICE_GFX::drawFloat(float floatNumber, uint8_t dp, int32_t poX, int32_t poY)
{
  if (!nice_gfx::detail::finiteValue(floatNumber)) return drawString("...", poX, poY);
  char str[14];               // Array to contain decimal string
  uint8_t ptr = 0;            // Initialise pointer for array
  int8_t  digits = 1;         // Count the digits to avoid array overflow
  float rounding = 0.5;       // Round up down delta
  bool negative = false;

  if (dp > 7) dp = 7; // Limit the size of decimal portion

  // Adjust the rounding value
  for (uint8_t i = 0; i < dp; ++i) rounding /= 10.0;

  if (floatNumber < -rounding) {   // add sign, avoid adding - sign to 0.0!
    str[ptr++] = '-'; // Negative number
    str[ptr] = 0; // Put a null in the array as a precaution
    digits = 0;   // Set digits to 0 to compensate so pointer value can be used later
    floatNumber = -floatNumber; // Make positive
    negative = true;
  }

  floatNumber += rounding; // Round up or down

  if (dp == 0) {
    if (negative) floatNumber = -floatNumber;
    // Use an exclusive power-of-two upper bound: converting LONG_MAX to float
    // can round it upward, making a <= LONG_MAX check incorrectly accept it.
    const double limit = double(~0UL >> 1) + 1.0;
    if (double(floatNumber) >= limit || double(floatNumber) < -limit)
      return drawString("...", poX, poY);
    return drawNumber((long)floatNumber, poX, poY);
  }

  // For error put ... in string and return (all NICE_GFX library fonts contain . character)
  if (floatNumber >= 2147483647) {
    strcpy(str, "...");
    return drawString(str, poX, poY);
  }
  // No chance of overflow from here on

  // Get integer part
  uint32_t temp = (uint32_t)floatNumber;

  // Put integer part into array
  niceGfxLongToString(temp, str + ptr, 10);

  // Find out where the null is to get the digit count loaded
  while ((uint8_t)str[ptr] != 0) ptr++; // Move the pointer along
  digits += ptr;                  // Count the digits

  str[ptr++] = '.'; // Add decimal point
  str[ptr] = '0';   // Add a dummy zero
  str[ptr + 1] = 0; // Add a null but don't increment pointer so it can be overwritten

  // Get the decimal portion
  floatNumber = floatNumber - temp;

  // Get decimal digits one by one and put in array
  // Limit digit count so we don't get a false sense of resolution
  uint8_t i = 0;
  while ((i < dp) && (digits < 9)) { // while (i < dp) for no limit but array size must be increased
    i++;
    floatNumber *= 10;       // for the next decimal
    temp = floatNumber;      // get the decimal
    niceGfxLongToString(temp, str + ptr, 10);
    ptr++; digits++;         // Increment pointer and digits count
    floatNumber -= temp;     // Remove that digit
  }

  // Finally we can plot the string and return pixel length
  return drawString(str, poX, poY);
}
