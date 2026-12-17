#include "RoundedRaster.h"

namespace {

// Work in logical coordinates, intersecting the actual sink (including a tile)
// before narrowing endpoints. A shape can span more than INT32_MAX pixels.
struct ShapeSink {
  NICE_GFX &target;
  uint32_t ink;
  int32_t left, top, right, bottom;  // inclusive

  ShapeSink(NICE_GFX &gfx, uint32_t color) : target(gfx), ink(color) {
    int32_t l, t, r, b;
    if (!gfx.getRasterClip(l, t, r, b) ||
        !nice_gfx::lineBounds(l, r, gfx.getOriginX(), left, right) ||
        !nice_gfx::lineBounds(t, b, gfx.getOriginY(), top, bottom)) {
      left = top = 0;
      right = bottom = -1;
    }
  }

  void box(int64_t x0, int64_t y0, int64_t x1, int64_t y1) const {
    if (x0 < left) x0 = left;
    if (y0 < top) y0 = top;
    if (x1 > right) x1 = right;
    if (y1 > bottom) y1 = bottom;
    if (x0 <= x1 && y0 <= y1)
      target.fillRect(int32_t(x0), int32_t(y0), int32_t(x1-x0+1), int32_t(y1-y0+1), ink);
  }

  void row(int64_t y, int64_t x0, int64_t x1) const { box(x0, y, x1, y); }
};

enum class CapStyle { Border, Quadrants, Solid };

// Scan from the rim towards the center. A boundary pixel belongs to the edge
// if it ends a row or if the preceding (narrower) row did not reach it.
void circularCap(const ShapeSink &sink, int64_t leftCenter, int64_t rightCenter,
                 int64_t centerY, int32_t radius, int direction, CapStyle style,
                 bool left = true, bool right = true) {
  if ((!left && !right) || radius <= 0 ||
      leftCenter - radius > sink.right || rightCenter + radius < sink.left) return;
  const int64_t first = std::min<int64_t>(radius, direction < 0
      ? centerY - sink.top : sink.bottom - centerY);
  const int64_t last = std::max<int64_t>(1, direction < 0
      ? centerY - sink.bottom : sink.top - centerY);
  if (first < last) return;
  const bool outline = style == CapStyle::Border || style == CapStyle::Quadrants;
  const auto extent = [=](uint32_t d) {
    return radius - int32_t(nice_gfx::detail::roundInset(radius, d));
  };
  int32_t previous = outline && first < radius ? extent(uint32_t(first + 1)) : -1;
  for (int64_t d = first; d >= last; --d) {
    const int64_t y = centerY + direction * d;
    const int32_t reach = extent(uint32_t(d));
    if (!outline || (d == radius && style == CapStyle::Border)) {
      sink.row(y, leftCenter - reach, rightCenter + reach);
    } else {
      // Quarter arcs omit the axis pixels; these belong to straight edges.
      const int32_t inner = std::max<int32_t>(1, previous >= reach ? reach : previous + 1);
      if (left) sink.row(y, leftCenter - reach, leftCenter - inner);
      if (right) sink.row(y, rightCenter + inner, rightCenter + reach);
    }
    previous = reach;
  }
}

// Pair symmetric rows and coalesce equal-width runs, including the central
// band. A clipped arc starts directly at its first visible row.
template<class UInt>
void solidDisc(const ShapeSink &sink, int64_t cx, int64_t cy, int32_t radius) {
  if (cx - radius > sink.right || cx + radius < sink.left) return;
  const int64_t first = std::max<int64_t>(0, std::max(sink.top - cy, cy - sink.bottom));
  const int64_t last = std::min<int64_t>(radius, std::max(cy - sink.top, sink.bottom - cy));
  if (first > last) return;
  const UInt budget = UInt(radius) * radius - (uint32_t(radius) + 1) / 2;
  uint32_t reach = radius - nice_gfx::detail::roundInset(radius, uint32_t(first), true);
  int64_t start = first;
  const auto paint = [&](int64_t end) {
    if (start == 0) sink.box(cx - reach, cy - end, cx + reach, cy + end);
    else {
      sink.box(cx - reach, cy - end, cx + reach, cy - start);
      sink.box(cx - reach, cy + start, cx + reach, cy + end);
    }
  };
  for (uint32_t d = uint32_t(first) + 1; d <= uint32_t(last); ++d) {
    const UInt square = UInt(d) * d;
    const auto fits = [&](uint32_t x) {
      return UInt(x) * x + square <= budget + std::max(x, d);
    };
    if (fits(reach)) continue;
    paint(d - 1);
    start = d;
    --reach;
    if (!fits(reach)) {
      // Even a tiny tile near the pole of a very large disc must be cheap.
      if (radius > 65535) reach = radius - nice_gfx::detail::roundInset(radius, d, true);
      else while (!fits(reach)) --reach;
    }
  }
  paint(last);
}

void roundedBox(const ShapeSink &sink, int64_t x, int64_t y, int32_t w, int32_t h,
                int32_t radius, bool solid) {
  if (w <= 0 || h <= 0) return;
  const int32_t r = std::max<int32_t>(0, std::min(radius, std::min(w, h) / 2));
  const int64_t right = x + w - 1, bottom = y + h - 1;
  if (solid) {
    sink.box(x, y + r, right, bottom - r);
  } else if (r == 0) {
    sink.row(y, x, right);
    if (h > 1) sink.row(bottom, x, right);
    sink.box(x, y + 1, x, bottom - 1);
    if (w > 1) sink.box(right, y + 1, right, bottom - 1);
    return;
  } else {
    sink.box(x, y + r, x, bottom - r);
    sink.box(right, y + r, right, bottom - r);
  }
  const CapStyle style = solid ? CapStyle::Solid : CapStyle::Border;
  circularCap(sink, x + r, right - r, y + r, r, -1, style);
  circularCap(sink, x + r, right - r, bottom - r, r, 1, style);
}

// Start from the preceding row. Adjacent boundaries usually differ by at
// most one pixel. Large changes (including clipping) use a bounded search.
template<class Predicate>
int32_t ellipseLimit(int32_t limit, Predicate accepts) {
  for (int probe = 0; probe < 2; ++probe, --limit) {
    if (limit < 0 || accepts(limit)) return limit;
  }
  int64_t valid = -1, invalid = int64_t(limit) + 1;
  while (invalid - valid > 1) {
    const int32_t mid = int32_t((valid + invalid) / 2);
    if (accepts(mid)) valid = mid;
    else invalid = mid;
  }
  return int32_t(valid);
}

// Sample the implicit ellipse x^2/a + y^2/b = 1 along the shallower axis.
// A transition between adjacent samples n-1 and n uses their mean squared
// distance n^2-n+1/2. Inverting the column test gives a whole horizontal run.
template<class Number>
void ellipseRows(const ShapeSink &sink, int64_t cx, int64_t cy, int32_t rx, int32_t ry,
                 bool solid) {
  const Number a = Number(rx) * rx, b = Number(ry) * ry;
  const int64_t first = std::max<int64_t>(0, std::max(sink.top - cy, cy - sink.bottom));
  const int64_t last = std::min<int64_t>(ry, std::max(cy - sink.top, sink.bottom - cy));
  if (first > last) return;
  const auto capEnd = [&](int64_t d, int32_t previous) {
    const Number limit = a * (2 * (b - Number(d) * (d - 1)) - 1);
    return ellipseLimit(previous, [&](Number x) { return 2 * x * x * b < limit; });
  };
  int32_t side = rx, boundary = capEnd(first, rx);
  for (int64_t d = first; d <= last; ++d) {
    const Number slope = a * d;
    if (side >= 0) {
      const Number rowLimit = 2 * a * (b - Number(d) * d);
      side = ellipseLimit(side, [&](Number x) {
        return b * (2 * x * (x - 1) + 1) < rowLimit;
      });
      if (b * side < slope) side = -1;
    }
    int32_t cap = boundary;
    boundary = capEnd(d + 1, cap);
    const int64_t inner = int64_t(boundary) + 1;
    if (cap < inner || b * inner > slope) cap = -1;
    else if (b * cap > slope) cap = int32_t(slope / b);

    const auto emit = [&](int64_t y) {
      if (solid) {
        const int32_t reach = std::max(side, cap);
        if (reach >= 0) sink.row(y, cx - reach, cx + reach);
        return;
      }
      if (cap >= 0) {
        sink.row(y, cx - cap, cx - inner);
        sink.row(y, cx + std::max<int64_t>(1, inner), cx + cap);
      }
      if (side >= 0 && (side > cap || side < inner)) {
        sink.row(y, cx - side, cx - side);
        if (side) sink.row(y, cx + side, cx + side);
      }
    };
    if (cy - d >= sink.top && cy - d <= sink.bottom) emit(cy - d);
    if (d && cy + d >= sink.top && cy + d <= sink.bottom) emit(cy + d);
  }
}

void ellipseShape(const ShapeSink &sink, int16_t x, int16_t y, int32_t rx, int32_t ry,
                  bool solid) {
  if (rx < 2 || ry < 2 || int64_t(x) - rx > sink.right || int64_t(x) + rx < sink.left) return;
  // Exact integer tests for display-sized ellipses. Larger offscreen radii
  // can exceed 64 bits in the fourth-degree products.
  if (rx <= 32767 && ry <= 32767) ellipseRows<int64_t>(sink, x, y, rx, ry, solid);
  else ellipseRows<double>(sink, x, y, rx, ry, solid);
}

struct ShapePoint {
  int32_t x, y;
};

struct TriangleEdge {
  ShapePoint low, high;
  TriangleEdge(ShapePoint a, ShapePoint b) : low(a), high(b) {
    if (a.y > b.y) std::swap(low, high);
  }
};

// An edge walks by its integer slope plus a fractional carry. Only the
// initial jump to the clip boundary needs a product of two coordinates.
struct EdgeWalker {
  uint32_t x, step, sign, rise, fraction, residual;

  EdgeWalker(const TriangleEdge &edge, int32_t start) {
    rise = uint32_t(edge.high.y) - uint32_t(edge.low.y);
    sign = edge.low.x <= edge.high.x ? 1u : UINT32_MAX;
    x = uint32_t(edge.low.x);
    const uint32_t span = (uint32_t(edge.high.x) - x) * sign;
    step = (span / rise) * sign;
    fraction = span % rise;
    residual = 0;
    if (start != edge.low.y) {
      const uint32_t offset = uint32_t(start) - uint32_t(edge.low.y);
      const uint64_t advance = uint64_t(offset) * span;
      x += uint32_t(advance / rise) * sign;
      residual = uint32_t(advance % rise);
    }
  }

  int32_t next() {
    const int32_t result = int32_t(x);
    const bool carry = residual >= rise - fraction;
    residual += fraction - (carry ? rise : 0u);
    x += step + (carry ? sign : 0u);
    return result;
  }
};

// A row's bit order and its transparency are independent. Decode only the
// visible bytes and submit one rectangle per contiguous run of equal bits.
void monoShape(const ShapeSink &sink, int32_t x, int32_t y, const uint8_t *bits,
               int32_t w, int32_t h, bool lsbFirst, const uint16_t *background) {
  if (!bits || w <= 0 || h <= 0) return;
  const int32_t start = int32_t(std::max<int64_t>(x, sink.left));
  const int32_t stop = std::min(x + w - 1, sink.right);
  const int32_t bottom = std::min(y + h - 1, sink.bottom);
  if (start > stop) return;
  const size_t stride = size_t(w + 7) / 8;
  for (int32_t row = std::max(y, sink.top); row <= bottom; ++row) {
    const uint8_t *source = bits + size_t(row - y) * stride;
    int32_t run = start;
    bool active = false;
    uint8_t byte = 0;
    for (int32_t col = start; col <= stop; ++col) {
      const int32_t index = col - x;
      const int32_t bit = index & 7;
      if (col == start || !bit) byte = pgm_read_byte(source + index / 8);
      const bool on = (byte & (lsbFirst ? 1 << bit : 128 >> bit)) != 0;
      if (on == active) continue;
      if (col > run && (active || background))
        sink.target.fillRect(run, row, col - run, 1, active ? sink.ink : *background);
      active = on;
      run = col;
    }
    if (active || background)
      sink.target.fillRect(run, row, stop - run + 1, 1, active ? sink.ink : *background);
  }
}

}  // namespace

void NICE_GFX::fillScreen(uint32_t color) {
  fillRect(0, 0, _width, _height, color);
}

void NICE_GFX::drawRect(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t color) {
  WriteScope scope(*this);
  roundedBox(ShapeSink(*this, color), x, y, w, h, 0, false);
}

void NICE_GFX::drawRoundRect(int32_t x, int32_t y, int32_t w, int32_t h, int32_t radius,
                             uint32_t color) {
  WriteScope scope(*this);
  roundedBox(ShapeSink(*this, color), x, y, w, h, radius, false);
}

void NICE_GFX::fillRoundRect(int32_t x, int32_t y, int32_t w, int32_t h, int32_t radius,
                             uint32_t color) {
  WriteScope scope(*this);
  roundedBox(ShapeSink(*this, color), x, y, w, h, radius, true);
}

void NICE_GFX::drawCircle(int32_t x, int32_t y, int32_t radius, uint32_t color) {
  if (radius <= 0) return;
  WriteScope scope(*this);
  const ShapeSink sink(*this, color);
  for (int sign : {-1, 1}) {
    circularCap(sink, x, x, y, radius, sign, CapStyle::Border);
    const int64_t tip = x + int64_t(sign) * radius;
    sink.row(y, tip, tip);
  }
}

void NICE_GFX::drawCircleHelper(int32_t x, int32_t y, int32_t radius, uint8_t mask,
                                uint32_t color) {
  WriteScope scope(*this);
  const ShapeSink sink(*this, color);
  circularCap(sink, x, x, y, radius, -1, CapStyle::Quadrants, mask & 1, mask & 2);
  circularCap(sink, x, x, y, radius,  1, CapStyle::Quadrants, mask & 8, mask & 4);
}

void NICE_GFX::fillCircle(int32_t x, int32_t y, int32_t radius, uint32_t color) {
  if (radius < 0) return;
  WriteScope scope(*this);
  const ShapeSink sink(*this, color);
  if (radius <= 32767) solidDisc<uint32_t>(sink, x, y, radius);
  else solidDisc<uint64_t>(sink, x, y, radius);
}

void NICE_GFX::fillCircleHelper(int32_t x, int32_t y, int32_t radius, uint8_t mask,
                                int32_t delta, uint32_t color) {
  WriteScope scope(*this);
  const ShapeSink sink(*this, color);
  const int64_t end = int64_t(x) + delta;
  if (mask & 2) circularCap(sink, x, end, y, radius, -1, CapStyle::Solid);
  if (mask & 1) circularCap(sink, x, end, y, radius,  1, CapStyle::Solid);
}

void NICE_GFX::drawEllipse(int16_t x, int16_t y, int32_t rx, int32_t ry, uint16_t color) {
  WriteScope scope(*this);
  ellipseShape(ShapeSink(*this, color), x, y, rx, ry, false);
}

void NICE_GFX::fillEllipse(int16_t x, int16_t y, int32_t rx, int32_t ry, uint16_t color) {
  WriteScope scope(*this);
  ellipseShape(ShapeSink(*this, color), x, y, rx, ry, true);
}

void NICE_GFX::drawTriangle(int32_t x0, int32_t y0, int32_t x1, int32_t y1,
                            int32_t x2, int32_t y2, uint32_t color) {
  WriteScope scope(*this);
  const ShapePoint points[] = {{x0,y0}, {x1,y1}, {x2,y2}, {x0,y0}};
  for (int i = 0; i != 3; ++i)
    drawLine(points[i].x, points[i].y, points[i+1].x, points[i+1].y, color);
}

void NICE_GFX::fillTriangle(int32_t x0, int32_t y0, int32_t x1, int32_t y1,
                            int32_t x2, int32_t y2, uint32_t color) {
  const ShapeSink sink(*this, color);
  const int32_t top = std::min({y0, y1, y2}), bottom = std::max({y0, y1, y2});
  const int32_t left = std::min({x0, x1, x2}), right = std::max({x0, x1, x2});
  if (top > sink.bottom || bottom < sink.top || left > sink.right || right < sink.left) return;
  WriteScope scope(*this);
  if (top == bottom) return sink.row(top, left, right);

  // Each nonhorizontal pair covers the intersection of its Y ranges.
  // Shared vertices belong to the outgoing edge except on the final row.
  const ShapePoint a{x0,y0}, b{x1,y1}, c{x2,y2};
  const TriangleEdge edges[] = {{a,b}, {b,c}, {c,a}};
  for (int i = 0; i != 3; ++i) {
    const TriangleEdge &u = edges[i], &v = edges[(i+1) % 3];
    if (u.low.y == u.high.y || v.low.y == v.high.y) continue;
    const int32_t begin = std::max({u.low.y, v.low.y, sink.top});
    const int32_t joint = std::min(u.high.y, v.high.y);
    const int32_t end = std::min(sink.bottom, joint - (joint < bottom));
    if (begin > end) continue;
    EdgeWalker p(u, begin), q(v, begin);
    for (int64_t y = begin; y <= end; ++y) {
      const int32_t x = p.next(), z = q.next();
      sink.row(y, std::min(x, z), std::max(x, z));
    }
  }
}

void NICE_GFX::drawBitmap(int16_t x, int16_t y, const uint8_t *bits, int16_t w, int16_t h,
                          uint16_t ink) {
  WriteScope scope(*this);
  monoShape(ShapeSink(*this, ink), x, y, bits, w, h, false, nullptr);
}

void NICE_GFX::drawBitmap(int16_t x, int16_t y, const uint8_t *bits, int16_t w, int16_t h,
                          uint16_t ink, uint16_t paper) {
  WriteScope scope(*this);
  monoShape(ShapeSink(*this, ink), x, y, bits, w, h, false, &paper);
}

void NICE_GFX::drawXBitmap(int16_t x, int16_t y, const uint8_t *bits, int16_t w, int16_t h,
                           uint16_t ink) {
  WriteScope scope(*this);
  monoShape(ShapeSink(*this, ink), x, y, bits, w, h, true, nullptr);
}

void NICE_GFX::drawXBitmap(int16_t x, int16_t y, const uint8_t *bits, int16_t w, int16_t h,
                           uint16_t ink, uint16_t paper) {
  WriteScope scope(*this);
  monoShape(ShapeSink(*this, ink), x, y, bits, w, h, true, &paper);
}


