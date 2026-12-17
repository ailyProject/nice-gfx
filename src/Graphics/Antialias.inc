#include "../Core/Math.h"

void NICE_GFX::drawLine(int32_t ax, int32_t ay, int32_t bx, int32_t by, uint32_t color) {
  int32_t left, top, right, bottom;
  if (!getRasterClip(left, top, right, bottom)) return;
  WriteScope write(*this);
  nice_gfx::rasterLine(ax, ay, bx, by, _xDatum, _yDatum, left, top, right, bottom,
    [this, color](int32_t x, int32_t y, int32_t w, int32_t h) {
      fillRect(x - _xDatum, y - _yDatum, w, h, color);
    });
}

uint16_t NICE_GFX::drawPixel(int32_t x, int32_t y, uint32_t color, uint8_t alpha, uint32_t bg) {
  const uint16_t base = bg == 0x00ffffff ? readPixel(x, y) : uint16_t(bg);
  const uint16_t result = fastBlend(alpha, color, base);
  drawPixel(x, y, result);
  return result;
}

namespace {
// Sample only the visible edge. Dispatch the opaque interior as horizontal
// spans, so a panel can use a single fill for many consecutive pixels.
struct CoverageSink : ShapeSink {
  uint32_t paper;

  CoverageSink(NICE_GFX &target, uint32_t color, uint32_t bg)
      : ShapeSink(target, color), paper(bg) {}

  void pixel(int32_t x, int32_t y, float amount) const {
    const auto color = amount >= 1 ? uint16_t(ink) : fastBlend(uint8_t(amount * 255.0f + 0.5f),
        ink, paper == 0x00ffffff ? target.readPixel(x, y) : uint16_t(paper));
    target.drawPixel(x, y, color);
  }

  template<class Sample>
  void shade(int64_t y, int64_t first, int64_t last, Sample coverage) const {
    first = std::max<int64_t>(first, left);
    last = std::min<int64_t>(last, right);
    if (first > last) return;
    const int32_t width = int32_t(last - first + 1);
    int32_t run = 0;
    for (int32_t i = 0; i < width; ++i) {
      const int32_t x = int32_t(first) + i;
      const float amount = coverage(x);
      if (amount >= 1.0f) continue;
      if (i > run) target.drawFastHLine(int32_t(first) + run, int32_t(y), i - run, ink);
      if (amount > 0.0f) pixel(x, int32_t(y), amount);
      run = i + 1;
    }
    if (run < width) target.drawFastHLine(int32_t(first) + run, int32_t(y), width - run, ink);
  }
};

// At a given height a ring intersects the positive X axis in one interval.
// Each end of that interval has an optional one-pixel radial transition.
struct RingRow {
  int32_t first, last, solidFirst, solidLast;
  float dy2;
  int32_t outer, inner;

  RingRow(int32_t radius, int32_t hole, int32_t dy, bool smooth)
      : dy2(float(dy) * float(dy)), outer(radius), inner(hole) {
    // All deltas fit unsigned 32 bits even if radius is INT32_MAX.
    const auto reach = [dy](uint32_t r) -> float {
      return sqrtf(float(r - uint32_t(dy)) * float(r + uint32_t(dy)));
    };
    solidLast = int32_t(std::min<uint32_t>(outer, uint32_t(reach(outer))));
    solidFirst = first = 0;
    if (dy < inner) {
      const float cut = reach(inner);
      const uint32_t whole = uint32_t(cut);
      solidFirst = int32_t(std::min<uint32_t>(inner, whole + (float(whole) < cut)));
      first = smooth ? int32_t(std::min<uint32_t>(inner, uint32_t(reach(inner - 1)))) : solidFirst;
    }
    last = smooth ? int32_t(std::min<uint32_t>(outer, uint32_t(reach(uint32_t(outer) + 1)))) : solidLast;
  }

  float opacity(int32_t dx) const {
    if (dx >= solidFirst && dx <= solidLast) return 1.0f;
    const float d = sqrtf(float(dx) * float(dx) + dy2);
    return dx < solidFirst ? (d - inner) + 1.0f : (outer - d) + 1.0f;
  }

  // Distances are nonnegative and the logical X range is already clipped.
  void segment(const CoverageSink &out, int64_t cx, int32_t y, int sign,
               int32_t nearX, int32_t farX) const {
    const int32_t begin = std::max(first, nearX), end = std::min(last, farX);
    if (begin > end) return;
    const int32_t a = std::max(begin, solidFirst), b = std::min(end, solidLast);
    if (a <= b)
      out.target.drawFastHLine(int32_t(sign > 0 ? cx + a : cx - b), y, b - a + 1, out.ink);
    const auto fringe = [&](int32_t start, int32_t stop) {
      for (uint32_t i = start; i <= uint32_t(stop); ++i) {
        const float alpha = opacity(int32_t(i));
        if (alpha > 0) out.pixel(int32_t(cx + sign * int32_t(i)), y, alpha);
      }
    };
    if (begin < a) fringe(begin, std::min(end, a - 1));
    if (b < end) fringe(std::max(begin, b + 1), end);
  }

  void side(const CoverageSink &out, int64_t cx, int32_t y, int sign) const {
    const int64_t low = std::max<int64_t>(1, sign > 0 ? out.left - cx : cx - out.right);
    const int64_t high = std::min<int64_t>(last, sign > 0 ? out.right - cx : cx - out.left);
    if (low <= high) segment(out, cx, y, sign, int32_t(low), int32_t(high));
  }
};

// The straight sections join centers (l,t) and (r,b). A zero-length
// straight section also handles circles without a second rasterizer.
void smoothBox(const CoverageSink &out, int64_t l, int64_t t, int64_t r, int64_t b,
               int32_t outer, int32_t inner, uint8_t mask) {
  if (l - outer > out.right || r + outer < out.left) return;
  if (!inner && mask == 15) {
    out.box(l - outer, t, r + outer, b);
  } else {
    if ((mask & 9) == 9) out.box(l - outer, t, l - inner, b);
    if ((mask & 6) == 6) out.box(r + inner, t, r + outer, b);
  }
  // The four corners of a fully visible filled surface share distances and
  // edge colors. This also covers circles, where the centers coincide.
  if (!inner && mask == 15 && l - outer >= out.left && r + outer <= out.right &&
      t - outer >= out.top && b + outer <= out.bottom) {
    for (int32_t d = 1; d <= outer; ++d) {
      const int32_t top = int32_t(t - d), bottom = int32_t(b + d);
      const RingRow band(outer, 0, d, true);
      const int32_t first = int32_t(l - band.solidLast);
      const int32_t count = int32_t(r + band.solidLast - first + 1);
      if (count > 0) {
        out.target.drawFastHLine(first, top, count, out.ink);
        out.target.drawFastHLine(first, bottom, count, out.ink);
      }
      for (int32_t x = band.solidLast + 1; x <= band.last; ++x) {
        const float coverage = band.opacity(x);
        if (coverage <= 0) continue;
        const int32_t left = int32_t(l - x), right = int32_t(r + x);
        if (out.paper == 0x00ffffff) {
          out.pixel(left, top, coverage);
          out.pixel(right, top, coverage);
          out.pixel(left, bottom, coverage);
          out.pixel(right, bottom, coverage);
        } else {
          const uint16_t color = fastBlend(uint8_t(coverage * 255.0f + 0.5f), out.ink, out.paper);
          out.target.drawPixel(left, top, color);
          out.target.drawPixel(right, top, color);
          out.target.drawPixel(left, bottom, color);
          out.target.drawPixel(right, bottom, color);
        }
      }
    }
    return;
  }
  const auto corners = [&](int64_t cy, int sign, bool west, bool east) {
    if (!west && !east) return;
    const int64_t start = std::max<int64_t>(1, sign < 0 ? cy - out.bottom : out.top - cy);
    const int64_t end = std::min<int64_t>(outer, sign < 0 ? cy - out.top : out.bottom - cy);
    for (int64_t dy = start; dy <= end; ++dy) {
      const int64_t y = cy + sign * dy;
      const RingRow band(outer, inner, dy, true);
      if (west && east && dy >= inner) {
        // Merge both solid runs and the straight edge into one submission.
        out.row(y, l - band.solidLast, r + band.solidLast);
        out.shade(y, l - band.last, l - band.solidLast - 1,
                  [&](int64_t x) { return band.opacity(l - x); });
        out.shade(y, r + band.solidLast + 1, r + band.last,
                  [&](int64_t x) { return band.opacity(x - r); });
      } else {
        if (west) band.side(out, l, y, -1);
        if (east) band.side(out, r, y, 1);
      }
    }
  };
  corners(t, -1, mask & 1, mask & 2);
  corners(b, 1, mask & 8, mask & 4);
}

struct ArcRay {
  float dx, dy;
  explicit ArcRay(uint32_t degrees) {
    // Keep axis-aligned endpoints exact at the seam and at quarter turns.
    if (degrees % 90 == 0) {
      dx = degrees == 90 ? -1 : degrees == 270 ? 1 : 0;
      dy = degrees == 180 ? -1 : dx == 0 ? 1 : 0;
    } else if (degrees % 90 == 45) {
      // Both components must have identical magnitudes, even at large radii.
      dx = degrees < 180 ? -0.70710678f : 0.70710678f;
      dy = degrees == 45 || degrees == 315 ? 0.70710678f : -0.70710678f;
    } else {
      const float angle = float(degrees) * 0.017453292519943295f;
      dx = -sinf(angle);
      dy = cosf(angle);
    }
  }
};

// Intersect a horizontal scanline with one oriented half-plane. For a
// clockwise sweep of at most 180 degrees both tests must hold. For a
// larger sweep either suffices, so merge the two ranges before painting.
struct ArcRange { int32_t lo, hi; };

struct ArcCut {
  float dxPerRow;
  bool horizontal, keepGreater;

  ArcCut(const ArcRay &ray, bool start)
      : dxPerRow(ray.dy ? ray.dx / ray.dy : 0), horizontal(ray.dy == 0),
        keepGreater(start == (horizontal ? ray.dx > 0 : ray.dy < 0)) {}

  ArcRange row(int32_t radius, int32_t dy) const {
    const ArcRange all{-radius, radius}, none{1, 0};
    if (horizontal) return !dy || ((dy > 0) == keepGreater) ? all : none;
    const float cut = dxPerRow * dy;
    if (cut >= 2147483648.0f || cut <= -2147483648.0f) {
      return (cut > 0) == keepGreater ? none : all;
    }
    const int32_t whole = int32_t(cut);
    const float fraction = cut - float(whole);
    if (keepGreater) return {std::max(-radius, whole + int32_t(fraction > 0)), radius};
    return {-radius, std::min(radius, whole - int32_t(fraction < 0))};
  }
};

enum class ArcCap { Hard, Flat, Round };

void arcRows(const CoverageSink &out, int32_t cx, int32_t cy, int32_t outer, int32_t inner,
             uint32_t from, uint32_t to, bool smooth, ArcCap cap) {
  if (outer < inner) std::swap(outer, inner);
  if (outer <= 0 || inner < 0 || int64_t(cx) - outer > out.right ||
      int64_t(cx) + outer < out.left) return;
  from = std::min<uint32_t>(360, from);
  to = std::min<uint32_t>(360, to);
  const uint32_t sweep = to < from ? to + 360 - from : to - from;
  if (!sweep && cap == ArcCap::Hard) return;
  if (sweep == 360 || !sweep) {
    if (smooth) {
      smoothBox(out, cx, cy, cx, cy, outer, inner, 15);
      return;
    }
  }

  const ArcRay start(from), finish(to);
  const bool wide = sweep > 180;
  const float middle = (float(outer) + inner) * 0.5f;
  const float capSize = float(outer - inner) * 0.5f + 1.0f;
  const int32_t left = int32_t(std::max<int64_t>(-outer, int64_t(out.left) - cx));
  const int32_t right = int32_t(std::min<int64_t>(outer, int64_t(out.right) - cx));
  const int64_t top = std::max<int64_t>(-outer, int64_t(out.top) - cy);
  const int64_t bottom = std::min<int64_t>(outer, int64_t(out.bottom) - cy);
  if (top > bottom || left > right) return;
  if (cap == ArcCap::Hard) {
    const ArcCut beginCut(start, true), endCut(finish, false);
    // Mirror the radial calculation. Angular limits and clipping remain
    // independent on the two rows, including for an off-center viewport.
    const int32_t first = int32_t(std::max<int64_t>(0, std::max(top, -bottom)));
    const int32_t last = int32_t(std::max(-top, bottom));
    for (uint32_t d = first; d <= uint32_t(last); ++d) {
      const RingRow ring(outer, inner, int32_t(d), smooth);
      const auto paint = [&](int32_t dy) {
        const int32_t y = cy + dy;
        const auto draw = [&](int32_t lo, int32_t hi) {
          lo = std::max(lo, left);
          hi = std::min(hi, right);
          if (lo > hi) return;
          if (lo < 0) ring.segment(out, cx, y, -1, std::max<int32_t>(1, -hi), -lo);
          if (hi >= 0) ring.segment(out, cx, y, 1, std::max<int32_t>(0, lo), hi);
        };
        if (sweep == 360) return draw(left, right);
        ArcRange u = beginCut.row(outer, dy), v = endCut.row(outer, dy);
        if (!wide) draw(std::max(u.lo, v.lo), std::min(u.hi, v.hi));
        else if (u.lo > u.hi) draw(v.lo, v.hi);
        else if (v.lo > v.hi) draw(u.lo, u.hi);
        else {
          if (u.lo > v.lo) std::swap(u, v);
          if (u.hi >= v.lo) draw(u.lo, std::max(u.hi, v.hi));
          else { draw(u.lo, u.hi); draw(v.lo, v.hi); }
        }
      };
      if (int32_t(d) <= bottom) paint(int32_t(d));
      if (d && -int32_t(d) >= top) paint(-int32_t(d));
    }
    return;
  }
  for (int64_t offset = top; offset <= bottom; ++offset) {
    const int32_t dy = int32_t(offset), y = cy + dy;
    const RingRow ring(outer, inner, dy < 0 ? -dy : dy, true);
    const float a = start.dx * float(dy), b = finish.dx * float(dy);
    const auto sample = [&](int32_t x) {
      const int32_t dx = x - cx;
      const float u = a - start.dy * float(dx);
      const float v = finish.dy * float(dx) - b;
      // Cross products measure signed distance to the two radial cuts.
      const float cut = wide ? std::max(u, v) : std::min(u, v);
      const float radial = ring.opacity(dx < 0 ? -dx : dx);
      if (cap == ArcCap::Flat) return std::min(radial, cut + 0.5f);
      if (cut >= 0) return radial;
      const auto capDistance2 = [&](const ArcRay &ray) {
        const float px = float(dx) - middle * ray.dx;
        const float py = float(dy) - middle * ray.dy;
        return px * px + py * py;
      };
      return capSize - sqrtf(std::min(capDistance2(start), capDistance2(finish)));
    };
    // Never walk the hole of a ring, even for a very large clipped gauge.
    if (ring.first > 0) {
      out.shade(y, int64_t(cx) - ring.last, int64_t(cx) - ring.first, sample);
      out.shade(y, int64_t(cx) + ring.first, int64_t(cx) + ring.last, sample);
    } else {
      out.shade(y, int64_t(cx) - ring.last, int64_t(cx) + ring.last, sample);
    }
  }
}
}  // namespace

void NICE_GFX::drawArc(int32_t x, int32_t y, int32_t r, int32_t ir, uint32_t from,
                       uint32_t to, uint32_t fg, uint32_t bg, bool smooth) {
  WriteScope write(*this);
  arcRows(CoverageSink(*this, fg, bg), x, y, r, ir, from, to, smooth, ArcCap::Hard);
}

void NICE_GFX::drawSmoothArc(int32_t x, int32_t y, int32_t r, int32_t ir, uint32_t from,
                             uint32_t to, uint32_t fg, uint32_t bg, bool rounded) {
  WriteScope write(*this);
  arcRows(CoverageSink(*this, fg, bg), x, y, r, ir, from, to, true,
          rounded ? ArcCap::Round : ArcCap::Flat);
}

void NICE_GFX::drawSmoothCircle(int32_t x, int32_t y, int32_t r, uint32_t fg, uint32_t bg) {
  if (r <= 0) return;
  WriteScope write(*this);
  smoothBox(CoverageSink(*this, fg, bg), x, y, x, y, r, r - 1, 15);
}

void NICE_GFX::fillSmoothCircle(int32_t x, int32_t y, int32_t r, uint32_t fg, uint32_t bg) {
  if (r <= 0) return;
  WriteScope write(*this);
  smoothBox(CoverageSink(*this, fg, bg), x, y, x, y, r, 0, 15);
}

void NICE_GFX::drawSmoothRoundRect(int32_t x, int32_t y, int32_t r, int32_t ir,
    int32_t w, int32_t h, uint32_t fg, uint32_t bg, uint8_t corners) {
  if (ir > r) std::swap(ir, r);
  if (ir < 0 || r <= 0 || !corners) return;
  const int64_t l = int64_t(x) + r, t = int64_t(y) + r;
  WriteScope write(*this);
  smoothBox(CoverageSink(*this, fg, bg), l, t, std::max(l, int64_t(x) + w - r),
            std::max(t, int64_t(y) + h - r), r, ir, corners);
}

void NICE_GFX::fillSmoothRoundRect(int32_t x, int32_t y, int32_t w, int32_t h,
    int32_t r, uint32_t fg, uint32_t bg) {
  if (w <= 0 || h <= 0) return;
  if (r <= 0) return fillRect(x, y, w, h, fg);
  r = std::min(r, std::min(w, h) / 2);
  WriteScope write(*this);
  smoothBox(CoverageSink(*this, fg, bg), int64_t(x) + r, int64_t(y) + r,
            int64_t(x) + w - r - 1, int64_t(y) + h - r - 1, r, 0, 15);
}

void NICE_GFX::drawSpot(float x, float y, float radius, uint32_t fg, uint32_t bg) {
  drawWedgeLine(x, y, x, y, radius, radius, fg, bg);
}

void NICE_GFX::drawWideLine(float ax, float ay, float bx, float by, float width,
                            uint32_t fg, uint32_t bg) {
  drawWedgeLine(ax, ay, bx, by, width * 0.5f, width * 0.5f, fg, bg);
}

void NICE_GFX::drawWedgeLine(float ax, float ay, float bx, float by, float ar, float br,
                             uint32_t fg, uint32_t bg) {
  if (!(ar >= 0 && br >= 0)) return;
  const CoverageSink out(*this, fg, bg);
  const float vx = bx - ax, vy = by - ay;
  const float length2 = vx * vx + vy * vy;
  const float reach = std::max(ar, br) + 0.5f;
  if (!nice_gfx::detail::finiteValue(length2) || !nice_gfx::detail::finiteValue(reach)) return;
  const float inverse = length2 > 0 ? 1.0f / length2 : 0.0f;
  const float base = length2 > 0 ? ar + 0.5f : reach;
  const float slope = vy ? vx / vy : 0;
  const float margin = reach * (1 + fabsf(slope));
  const auto coordinate = [](float value) {
    if (value >= 2147483648.0f) return int32_t(INT32_MAX);
    if (value <= -2147483648.0f) return int32_t(INT32_MIN);
    return int32_t(value);
  };
  const int32_t y0 = std::max(out.top, coordinate(ceilf(std::min(ay, by) - reach)));
  const int32_t y1 = std::min(out.bottom, coordinate(floorf(std::max(ay, by) + reach)));
  if (y0 > y1) return;
  WriteScope write(*this);
  for (int64_t y = y0; y <= y1; ++y) {
    const float dy = float(int32_t(y)) - ay;
    float first = std::min(ax, bx) - reach, last = std::max(ax, bx) + reach;
    // Restrict the candidate interval to the part of the axis within one
    // radius of this scanline. Long diagonals then cost O(length * width).
    if (vy) {
      const float center = ax + dy * slope;
      first = std::max(first, center - margin);
      last = std::min(last, center + margin);
    }
    out.shade(y, coordinate(ceilf(first)), coordinate(floorf(last)), [&](int32_t x) {
      const float dx = float(x) - ax;
      const float t = std::max(0.0f, std::min(1.0f, (dx * vx + dy * vy) * inverse));
      const float px = dx - t * vx, py = dy - t * vy;
      const float limit = base + t * (br - ar);
      const float d2 = px * px + py * py;
      if (d2 >= limit * limit) return 0.0f;
      if (limit >= 1 && d2 <= (limit - 1) * (limit - 1)) return 1.0f;
      return limit - sqrtf(d2);
    });
  }
}

void NICE_GFX::drawFastVLine(int32_t x, int32_t y, int32_t h, uint32_t color)
{
  fillRect(x,y,1,h,color);
}

void NICE_GFX::drawFastHLine(int32_t x, int32_t y, int32_t w, uint32_t color)
{
  fillRect(x,y,w,1,color);
}

void NICE_GFX::fillRect(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t color)
{
  if (_vpOoB) return;
  nice_gfx::ClippedRect r;
  if (!nice_gfx::clipRect(x,y,w,h,_xDatum,_yDatum,_vpX,_vpY,_vpW,_vpH,r)) return;
  beginPanelWrite();
  if (_runtimeStatus == nice_gfx::Status::Ok)
    setWindow(r.x, r.y, r.x + r.width - 1, r.y + r.height - 1);
  if (_runtimeStatus==nice_gfx::Status::Ok) pushBlock(uint16_t(color),uint32_t(r.width)*uint32_t(r.height));
  endPanelWrite();
}

void NICE_GFX::fillRectVGradient(int16_t x, int16_t y, int16_t w, int16_t h, uint32_t color1, uint32_t color2)
{
  nice_gfx::ClippedRect r;
  if (_vpOoB || !nice_gfx::clipRect(x,y,w,h,_xDatum,_yDatum,_vpX,_vpY,_vpW,_vpH,r)) return;
  WriteScope write(*this);
  const auto colorAt = [&](int32_t row) -> uint16_t {
    const uint8_t alpha=h==1?255:uint8_t(255-uint32_t(r.sourceY+row)*255/uint32_t(h-1));
    return alpha==255?uint16_t(color1):alpha==0?uint16_t(color2):fastBlend(alpha,color1,color2);
  };
  // RGB565 quantization gives adjacent rows the same color. Submit each run
  // once, retaining the original interpolation and clipped source positions.
  int32_t first=0;
  uint16_t color=colorAt(0);
  for (int32_t row=1;row<=r.height;++row) {
    const uint16_t next=row<r.height?colorAt(row):color;
    if (row<r.height && next==color) continue;
    fillRect(x+r.sourceX,y+r.sourceY+first,r.width,row-first,color);
    first=row;
    color=next;
  }
}

void NICE_GFX::fillRectHGradient(int16_t x, int16_t y, int16_t w, int16_t h, uint32_t color1, uint32_t color2)
{
  nice_gfx::ClippedRect r;
  if (_vpOoB || !nice_gfx::clipRect(x,y,w,h,_xDatum,_yDatum,_vpX,_vpY,_vpW,_vpH,r)) return;
  WriteScope write(*this);
  const auto colorAt = [&](int32_t col) -> uint16_t {
    const uint8_t alpha=w==1?255:uint8_t(255-uint32_t(r.sourceX+col)*255/uint32_t(w-1));
    return alpha==255?uint16_t(color1):alpha==0?uint16_t(color2):fastBlend(alpha,color1,color2);
  };
  // Group identical columns so a horizontal gradient does not degenerate
  // into one framebuffer/driver submission per column (or per pixel).
  int32_t first=0;
  uint16_t color=colorAt(0);
  for (int32_t col=1;col<=r.width;++col) {
    const uint16_t next=col<r.width?colorAt(col):color;
    if (col<r.width && next==color) continue;
    fillRect(x+r.sourceX+first,y+r.sourceY,col-first,r.height,color);
    first=col;
    color=next;
  }
}
