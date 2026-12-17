// A clipped image keeps the original source pitch. Only opaque RGB565 can
// be passed straight through as a single rectangular view. Masks and color
// keys share the same run walker and never modify the caller's buffer.
void NICE_GFX::submitRgb(int32_t x, int32_t y, int32_t w, int32_t h, const uint16_t *pixels,
                         bool native, bool flash, int32_t key, const uint8_t *mask) {
  using namespace nice_gfx;
  if (!_panel || !pixels) { _runtimeStatus = Status::InvalidArgument; return; }
  ClippedRect view;
  if (_vpOoB || !clipRect(x, y, w, h, _xDatum, _yDatum, _vpX, _vpY, _vpW, _vpH, view)) return;
  if (uint64_t(w) * h > SIZE_MAX / 2) { _runtimeStatus = Status::InvalidArgument; return; }
  const PixelOrder order = native ? PixelOrder::Native : PixelOrder::Wire;
  const auto at = [&](int32_t sx, int32_t sy) { return pixels + size_t(sy) * w + sx; };
#if !defined(__AVR__) && !defined(ESP8266)
  // Flash and RAM share an address space on these targets.
  flash = false;
#endif
  const auto send = [&](int32_t tx, int32_t ty, int32_t sx, int32_t sy,
                        int32_t width, int32_t height) -> Status {
    const uint16_t *source = at(sx, sy);
#if defined(__AVR__) || defined(ESP8266)
    if (flash) {
      Status status = _panel->window(tx, ty, tx + width - 1, ty + height - 1);
      uint16_t chunk[pixelBufferPixels];
      for (int32_t row = 0; row < height && status == Status::Ok; ++row) {
        for (int32_t col = 0; col < width && status == Status::Ok; ) {
          const int32_t n = std::min<int32_t>(width - col, pixelBufferPixels);
          for (int32_t i = 0; i < n; ++i)
            chunk[i] = pgm_read_word(source + size_t(row) * w + col + i);
          status = _panel->pixels(PixelView(chunk, n, 1, 0, order));
          col += n;
        }
      }
      return status;
    }
#endif
#if defined(CONFIG_IDF_TARGET_ESP32S31)
    if (!tx && !ty && width == _width && height == _height && width == w && _panel->supportsFrameBlit())
      source = flashImageCache_.resolve(source, size_t(width) * height);
#endif
    return _panel->flush(tx, ty, PixelView(source, width, height, w, order), false);
  };
  if (!mask && key < 0) {
    _runtimeStatus = send(view.x, view.y, view.sourceX, view.sourceY, view.width, view.height);
    return;
  }
  const size_t pitch = (size_t(w) + 7) / 8;
  const uint16_t skip = native ? uint16_t(key) : wireWord(uint16_t(key));
  _runtimeStatus = rasterRuns(view, [&](int32_t sx, int32_t sy) {
    if (mask) return (mask[size_t(sy) * pitch + sx / 8] & (0x80 >> (sx & 7))) != 0;
    const uint16_t *p = at(sx, sy);
    return (flash ? pgm_read_word(p) : *p) != skip;
  }, [&](int32_t tx, int32_t ty, int32_t sx, int32_t sy, int32_t n) {
    return send(tx, ty, sx, sy, n, 1);
  });
}

void NICE_GFX::pushRect(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t *data) {
  submitRgb(x, y, w, h, data, false, false);
}

void NICE_GFX::pushImage(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t *data) {
  submitRgb(x, y, w, h, data, _swapBytes, false);
}

void NICE_GFX::pushImage(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t *data, uint16_t key) {
  submitRgb(x, y, w, h, data, _swapBytes, false, key);
}

void NICE_GFX::pushImage(int32_t x, int32_t y, int32_t w, int32_t h, const uint16_t *data) {
  submitRgb(x, y, w, h, data, _swapBytes, true);
}

void NICE_GFX::pushImage(int32_t x, int32_t y, int32_t w, int32_t h, const uint16_t *data, uint16_t key) {
  submitRgb(x, y, w, h, data, _swapBytes, true, key);
}

void NICE_GFX::pushMaskedImage(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t *data, uint8_t *mask) {
  if (!mask) { _runtimeStatus = nice_gfx::Status::InvalidArgument; return; }
  submitRgb(x, y, w, h, data, _swapBytes, false, -1, mask);
}

// Contiguous output can stream across scanlines in one panel window. With a
// transparent index, each run has its own destination and may skip pixels.
void NICE_GFX::submitIndexed(int32_t x, int32_t y, int32_t w, int32_t h, const uint8_t *indices,
                             bool rgb332, const uint16_t *palette, bool flash, int key) {
  using namespace nice_gfx;
  if (!_panel || !indices) { _runtimeStatus = Status::InvalidArgument; return; }
  ClippedRect view;
  if (_vpOoB || !clipRect(x, y, w, h, _xDatum, _yDatum, _vpX, _vpY, _vpW, _vpH, view)) return;
  const unsigned group = rgb332 ? 1 : palette ? 2 : 8;
  if ((uint64_t(w) + group - 1) / group * h > SIZE_MAX) {
    _runtimeStatus = Status::InvalidArgument;
    return;
  }
  if (key < 0) {
    _runtimeStatus = _panel->window(view.x, view.y, view.x + view.width - 1, view.y + view.height - 1);
    if (_runtimeStatus != Status::Ok) return;
  } else if (group == 8) key = 0;  // Monochrome transparency always skips background bits.
  const auto read = [&](size_t offset) -> uint8_t {
    return flash ? pgm_read_byte(indices + offset) : indices[offset];
  };
  const auto send = [&](int32_t tx, int32_t ty, const uint16_t *pixels, size_t n) {
    const PixelView row(pixels, n);
    return key < 0 ? _panel->pixels(row) : _panel->flush(tx, ty, row, false);
  };
  if (rgb332) _runtimeStatus = rasterIndexed<8,true>(w, view, read, palette, bitmap_fg, bitmap_bg, key, send);
  else if (palette) _runtimeStatus = rasterIndexed<4,true>(w, view, read, palette, bitmap_fg, bitmap_bg, key, send);
  else _runtimeStatus = rasterIndexed<1,true>(w, view, read, palette, bitmap_fg, bitmap_bg, key, send);
}

void NICE_GFX::pushImage(int32_t x, int32_t y, int32_t w, int32_t h, uint8_t *data,
                         bool rgb332, uint16_t *palette) {
  submitIndexed(x, y, w, h, data, rgb332, palette, false);
}

void NICE_GFX::pushImage(int32_t x, int32_t y, int32_t w, int32_t h, const uint8_t *data,
                         bool rgb332, uint16_t *palette) {
  submitIndexed(x, y, w, h, data, rgb332, palette, true);
}

void NICE_GFX::pushImage(int32_t x, int32_t y, int32_t w, int32_t h, uint8_t *data,
                         uint8_t key, bool rgb332, uint16_t *palette) {
  submitIndexed(x, y, w, h, data, rgb332, palette, false, key);
}

void NICE_GFX::setSwapBytes(bool enabled) { _swapBytes = enabled; }
bool NICE_GFX::getSwapBytes() { return _swapBytes; }

void NICE_GFX::readRectRGB(int32_t x, int32_t y, int32_t w, int32_t h, uint8_t *rgb) {
  using namespace nice_gfx;
  if (!_panel || !rgb) { _runtimeStatus = Status::InvalidArgument; return; }
  ClippedRect view;
  if (_vpOoB || !clipRect(x, y, w, h, _xDatum, _yDatum, _vpX, _vpY, _vpW, _vpH, view)) return;
  if (uint64_t(w) * h > SIZE_MAX / 3) { _runtimeStatus = Status::InvalidArgument; return; }
  uint16_t chunk[64];
  for (int32_t row = 0; row < view.height; ++row) {
    uint8_t *p = rgb + 3 * (size_t(view.sourceY + row) * w + view.sourceX);
    for (int32_t col = 0; col < view.width; col += 64) {
      const int32_t n = std::min<int32_t>(64, view.width - col);
      _runtimeStatus = _panel->readRect(view.x + col, view.y + row, n, 1, chunk);
      if (_runtimeStatus != Status::Ok) return;
      for (int32_t i = 0; i < n; ++i) {
        const uint32_t color = color16to24(chunk[i]);
        *p++ = uint8_t(color >> 16);
        *p++ = uint8_t(color >> 8);
        *p++ = uint8_t(color);
      }
    }
  }
}
