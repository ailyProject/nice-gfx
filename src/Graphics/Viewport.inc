#include "../Core/Geometry.h"

// Keep the clip in absolute, half-open coordinates. The drawing origin can
// change independently, including after a partially visible viewport is set.
void NICE_GFX::resetViewport() {
  _vpDatum = false;
  _vpOoB = false;
  _xDatum = _vpX = 0;
  _yDatum = _vpY = 0;
  // Virtual dimensions account for rotation and packed Sprite storage.
  _xWidth = _vpW = width();
  _yHeight = _vpH = height();
}

void NICE_GFX::setViewport(int32_t x, int32_t y, int32_t w, int32_t h, bool relative) {
  resetViewport();
  nice_gfx::ClippedRect view;
  if (!nice_gfx::clipRect(x, y, w, h, 0, 0, 0, 0, _vpW, _vpH, view)) {
    _vpOoB = true;
    return;
  }
  _vpX = view.x;
  _vpY = view.y;
  _vpW = view.x + view.width;
  _vpH = view.y + view.height;
  if (relative) {
    _vpDatum = true;
    _xDatum = x;
    _yDatum = y;
    _xWidth = w;
    _yHeight = h;
  }
}

int32_t NICE_GFX::getViewportX() { return _xDatum; }
int32_t NICE_GFX::getViewportY() { return _yDatum; }
int32_t NICE_GFX::getViewportWidth() { return _xWidth; }
int32_t NICE_GFX::getViewportHeight() { return _yHeight; }
bool NICE_GFX::getViewportDatum() { return _vpDatum; }

bool NICE_GFX::checkViewport(int32_t x, int32_t y, int32_t w, int32_t h) {
  return clipAddrWindow(&x, &y, &w, &h);
}

bool NICE_GFX::clipAddrWindow(int32_t *x, int32_t *y, int32_t *w, int32_t *h) {
  if (_vpOoB || !x || !y || !w || !h) return false;
  nice_gfx::ClippedRect visible;
  if (!nice_gfx::clipRect(*x, *y, *w, *h, _xDatum, _yDatum,
                          _vpX, _vpY, _vpW, _vpH, visible)) return false;
  *x = visible.x;
  *y = visible.y;
  *w = visible.width;
  *h = visible.height;
  return true;
}

bool NICE_GFX::clipWindow(int32_t *xs, int32_t *ys, int32_t *xe, int32_t *ye) {
  if (_vpOoB || !xs || !ys || !xe || !ye) return false;
  // Endpoints are inclusive. Their difference can exceed INT32_MAX.
  const int64_t left = std::max<int64_t>(_vpX, int64_t(*xs) + _xDatum);
  const int64_t top = std::max<int64_t>(_vpY, int64_t(*ys) + _yDatum);
  const int64_t right = std::min<int64_t>(_vpW - 1, int64_t(*xe) + _xDatum);
  const int64_t bottom = std::min<int64_t>(_vpH - 1, int64_t(*ye) + _yDatum);
  if (left > right || top > bottom) return false;
  *xs = int32_t(left);
  *ys = int32_t(top);
  *xe = int32_t(right);
  *ye = int32_t(bottom);
  return true;
}

void NICE_GFX::frameViewport(uint16_t color, int32_t thickness) {
  if (_vpOoB || !thickness || _vpX >= _vpW || _vpY >= _vpH) return;

  // Frame the visible clip in screen coordinates, even with a custom origin.
  const int32_t savedX = _xDatum, savedY = _yDatum;
  const int32_t left = _vpX, top = _vpY, right = _vpW, bottom = _vpH;
  const bool relative = _vpDatum;
  _xDatum = _yDatum = 0;
  if (thickness < 0) {
    _vpDatum = false;
    _vpX = _vpY = 0;
    _vpW = width();
    _vpH = height();
  }

  // Split each axis into a leading border, interior and trailing border.
  // Saturating the inset prevents overlapping strips on very small surfaces.
  struct Axis { int32_t first, innerFirst, innerEnd, end; };
  const auto split = [thickness](int32_t first, int32_t end, int32_t limit) -> Axis {
    if (thickness < 0) {
      return {std::max<int32_t>(0, first + thickness), first, end,
              int32_t(std::min<int64_t>(limit, int64_t(end) - thickness))};
    }
    const int32_t inset = std::min<int32_t>(thickness, (end - first + 1) / 2);
    return {first, first + inset, std::max<int32_t>(first + inset, end - inset), end};
  };
  const Axis x = split(left, right, _vpW), y = split(top, bottom, _vpH);
  const auto paint = [&](int32_t x0, int32_t y0, int32_t x1, int32_t y1) {
    if (x1 > x0 && y1 > y0) fillRect(x0, y0, x1 - x0, y1 - y0, color);
  };
  paint(x.first, y.first, x.end, y.innerFirst);
  paint(x.first, y.innerEnd, x.end, y.end);
  paint(x.first, y.innerFirst, x.innerFirst, y.innerEnd);
  paint(x.innerEnd, y.innerFirst, x.end, y.innerEnd);

  _vpX = left;
  _vpY = top;
  _vpW = right;
  _vpH = bottom;
  _xDatum = savedX;
  _yDatum = savedY;
  _vpDatum = relative;
}
