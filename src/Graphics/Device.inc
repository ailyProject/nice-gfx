NICE_GFX::NICE_GFX(int16_t w, int16_t h)
    : textcolor(GFX_WHITE), textbgcolor(GFX_BLACK),
      bitmap_fg(GFX_WHITE), bitmap_bg(GFX_BLACK),
      textsize(1), textdatum(TL_DATUM), rotation(0),
      locked(true), inTransaction(false),
      _init_width(w), _init_height(h), _width(w), _height(h),
      _xPivot(0), _yPivot(0), cursor_x(0), cursor_y(0), padX(0),
      textwrapX(true), textwrapY(false), _swapBytes(false),
      _utf8(true), _psram_enable(nice_gfx::platform::psramFound()) {
#if !defined(NICE_GFX_NO_BUILTIN_FONT)
  _monoFont = &nice_gfx::fonts::GfxMonoLatin16;
#endif
  resetViewport();
}

NICE_GFX::NICE_GFX(nice_gfx::Backend &panel) : NICE_GFX(panel.width(), panel.height()) {
  _panel = &panel;
}

NICE_GFX::~NICE_GFX() { if (_panel) _panel->finish(); }

nice_gfx::Status NICE_GFX::selectBackend(nice_gfx::Backend &panel) {
  using nice_gfx::Status;
  if (!panel.ready()) return _runtimeStatus = Status::NotInitialized;
  if (_writeDepth || (_panel && (_panel->busy() || _panel->frameOpen())) ||
      panel.busy() || panel.frameOpen()) return _runtimeStatus = Status::Busy;
  _panel = &panel;
  rotation = panel.rotation();
  _width = panel.width();
  _height = panel.height();
  resetViewport();
  return _runtimeStatus = Status::Ok;
}

void NICE_GFX::begin() { beginChecked(); }

void NICE_GFX::setRotation(uint8_t orientation) {
  if (!_panel) return;
  _runtimeStatus = _panel->setRotation(orientation);
  if (_runtimeStatus != nice_gfx::Status::Ok) return;
  rotation = _panel->rotation();
  _width = _panel->width();
  _height = _panel->height();
  resetViewport();
}

uint8_t NICE_GFX::getRotation() { return rotation; }

void NICE_GFX::setOrigin(int32_t x, int32_t y) {
  _xDatum = x;
  _yDatum = y;
}

int32_t NICE_GFX::getOriginX() { return _xDatum; }
int32_t NICE_GFX::getOriginY() { return _yDatum; }

// A flash program starts with a record count. Each record encodes an opcode,
// a seven-bit payload size and an optional trailing delay (flag bit 7).
void NICE_GFX::commandList(const uint8_t *program) {
  using nice_gfx::Status;
  if (!program) { _runtimeStatus = Status::InvalidArgument; return; }
  if (!_panel) { _runtimeStatus = Status::NotInitialized; return; }

  const uint8_t count = pgm_read_byte(program);
  const uint8_t *record = program + 1;
  uint8_t payload[127];
  for (unsigned i = 0; i < count; ++i) {
    const uint8_t flags = pgm_read_byte(record + 1);
    const size_t size = flags & 0x7f;
    // Materialize one contiguous payload for backends that require RAM.
    for (size_t n = 0; n < size; ++n) payload[n] = pgm_read_byte(record + 2 + n);
    _runtimeStatus = _panel->command(pgm_read_byte(record), size ? payload : nullptr, size);
    if (_runtimeStatus != Status::Ok) return;

    record += size + 2;
    if (flags & 0x80) {
      const uint8_t delay = pgm_read_byte(record);
      nice_gfx::platform::delayMs(delay == 0xff ? 500 : delay);
      ++record;
    }
  }
}

void NICE_GFX::writecommand(uint16_t command) { writecommand(command, nullptr, 0); }

void NICE_GFX::writecommand(uint16_t command, const uint8_t *data, uint32_t len) {
  if (_panel) _runtimeStatus = _panel->command(command, data, len);
}

void NICE_GFX::writeRegister8(uint16_t address, uint8_t value) { writecommand(address, &value, 1); }

void NICE_GFX::writeRegister16(uint16_t address, uint16_t value) {
  if (_panel) _runtimeStatus = _panel->writeRegister16(address, value);
}

void NICE_GFX::writedata(uint8_t value) {
  if (_panel) _runtimeStatus = _panel->data(&value, 1);
}

namespace {
// A backend may select each register byte separately. Preserve the first
// failure and discard partial values so that lastError() remains meaningful.
uint32_t readPanelRegister(nice_gfx::Backend *panel, nice_gfx::Status &status,
                           uint16_t command, uint8_t index, unsigned bytes) {
  if (!panel) return 0;
  uint32_t result = 0;
  for (unsigned i = 0; i < bytes; ++i) {
    uint8_t data = 0;
    status = panel->readIndexedCommand(command, uint8_t(index + i), data);
    if (status != nice_gfx::Status::Ok) return 0;
    result = (result << 8) | data;
  }
  return result;
}
}  // namespace

uint8_t NICE_GFX::readcommand8(uint16_t command, uint8_t index) {
  return uint8_t(readPanelRegister(_panel, _runtimeStatus, command, index, 1));
}

uint16_t NICE_GFX::readcommand16(uint16_t command, uint8_t index) {
  return uint16_t(readPanelRegister(_panel, _runtimeStatus, command, index, 2));
}

uint32_t NICE_GFX::readcommand32(uint16_t command, uint8_t index) {
  return readPanelRegister(_panel, _runtimeStatus, command, index, 4);
}

uint16_t NICE_GFX::readPixel(int32_t x, int32_t y) {
  uint16_t color = 0;
  nice_gfx::ClippedRect r;
  if (!_panel || _vpOoB ||
      !nice_gfx::clipRect(x, y, 1, 1, _xDatum, _yDatum, _vpX, _vpY, _vpW, _vpH, r)) return 0;
  _runtimeStatus = _panel->readPixel(r.x, r.y, color);
  return color;
}

void NICE_GFX::readRect(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t *data) {
  if (!_panel || !data) { _runtimeStatus = nice_gfx::Status::InvalidArgument; return; }
  PI_CLIP;
  if (uint64_t(w) * h > SIZE_MAX / 2) { _runtimeStatus = nice_gfx::Status::InvalidArgument; return; }
  for (int32_t row = 0; row < dh; ++row) {
    uint16_t *out = data + size_t(row + dy)*size_t(w) + size_t(dx);
    _runtimeStatus = _panel->readRect(x, y + row, dw, 1, out);
    if (_runtimeStatus != nice_gfx::Status::Ok) return;
    // The established readRect API returns wire-order RGB565 for pushRect.
    for (int32_t i=0; i<dw; ++i) out[i] = nice_gfx::wireWord(out[i]);
  }
}
