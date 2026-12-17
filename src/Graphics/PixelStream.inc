void NICE_GFX::setAddrWindow(int32_t x, int32_t y, int32_t w, int32_t h) {
  const int64_t right = int64_t(x) + w - 1, bottom = int64_t(y) + h - 1;
  if (w <= 0 || h <= 0 || right > INT32_MAX || bottom > INT32_MAX) {
    _runtimeStatus = nice_gfx::Status::InvalidArgument;
    return;
  }
  beginPanelWrite();
  if (!_panel || _runtimeStatus == nice_gfx::Status::Ok)
    setWindow(x, y, int32_t(right), int32_t(bottom));
  endPanelWrite();
}

void NICE_GFX::setWindow(int32_t left, int32_t top, int32_t right, int32_t bottom) {
  if (_panel) _runtimeStatus = _panel->window(left, top, right, bottom);
}

void NICE_GFX::drawPixel(int32_t x, int32_t y, uint32_t color) {
  if (!_panel || _vpOoB || (!locked && _runtimeStatus != nice_gfx::Status::Ok)) return;
  const int64_t px = int64_t(x) + _xDatum, py = int64_t(y) + _yDatum;
  if (px < _vpX || px >= _vpW || py < _vpY || py >= _vpH) return;
  _runtimeStatus = _panel->window(int32_t(px), int32_t(py), int32_t(px), int32_t(py));
  if (_runtimeStatus == nice_gfx::Status::Ok) _runtimeStatus = _panel->fill(uint16_t(color), 1);
}

void NICE_GFX::pushColor(uint16_t color) {
  beginPanelWrite();
  appendPixel(color);
  endPanelWrite();
}

void NICE_GFX::startWrite() {
  if (_writeDepth == UINT32_MAX) { _runtimeStatus = nice_gfx::Status::InvalidArgument; return; }
  if (++_writeDepth != 1) return;
  begin_nin_write();
  inTransaction = true;
}

void NICE_GFX::endWrite() {
  if (!_writeDepth || --_writeDepth) return;
  inTransaction = false;
  end_nin_write();
}
