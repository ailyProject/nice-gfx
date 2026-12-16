#pragma once

#include "../Shapes.h"

#ifndef NICE_GFX_ENABLE_SMOOTH_SHAPES
#define NICE_GFX_ENABLE_SMOOTH_SHAPES 1
#endif

namespace nice_gfx { namespace htmlui { namespace detail {

// Four horizontal chords describe the covered part of this pixel row.
// Only pixels between the shortest and longest reach require blending.
struct EllipseRow {
  float reach[4];
  int solid, end;

  EllipseRow(float cx, float rx, float ry, float dy) {
    float lo = rx, hi = 0;

    for (int i = 0; i < 4; ++i) {
      const float y = dy + (2 * i - 3) * 0.125f;
      const float x = ry > 0 && rx > 0 && fabsf(y) < ry
        ? rx * sqrtf(1 - y * y / (ry * ry)) : 0;

      reach[i] = x + 0.5f;
      lo = std::min(lo, x);
      hi = std::max(hi, x);
    }

    solid = int(floorf(cx + lo - 0.5f));
    end = int(ceilf(cx + hi + 0.5f));
  }

  int coverage(float distance) const {
    float area = 0;

    for (float x : reach) {
      const float length = distance == 0 ? 2 * x - 1 : x - distance;
      area += std::min(1.0f, std::max(0.0f, length));
    }

    return int(area * 3.75f + 0.5f);
  }
};

inline uint16_t ellipseColor(uint16_t bg, uint16_t stroke, uint16_t fill, int outer, int inner) {
  const auto channel = [&](int shift, int mask) {
    const int sum = ((bg >> shift) & mask) * (15 - outer)
                  + ((stroke >> shift) & mask) * (outer - inner)
                  + ((fill >> shift) & mask) * inner;
    return ((sum + 7) / 15) << shift;
  };

  return uint16_t(channel(11, 31) | channel(5, 63) | channel(0, 31));
}

template<class Canvas>
void paintSmoothEllipse(Canvas &canvas, const ShapeDesc &shape, Rect box, Rect clip) {
  clip = shape_raster::intersection(box, clip);
  if (clip.width <= 0 || clip.height <= 0) return;

  const float cx = (box.width - 1) * 0.5f, cy = (box.height - 1) * 0.5f;
  const bool circle = shape.type == ShapeType::Circle;
  const float rx = circle ? std::min(cx, cy) : cx;
  const float ry = circle ? rx : cy;
  const int stroke = shape.flags & ShapeStroke ? shape.strokeWidth : 0;
  const bool filled = shape.flags & ShapeFill;
  const int left = clip.x - box.x, right = left + clip.width;

  for (int y = clip.y; y < clip.y + clip.height; ++y) {
    const float dy = float(y - box.y) - cy;
    const EllipseRow outer(cx, rx, ry, dy);
    const EllipseRow inner(cx, rx - stroke, ry - stroke, dy);
    const int from = std::max(left, int(box.width) - outer.end);
    const int to = std::min(right, outer.end);

    for (int x = from; x < to; ) {
      const int mirror = std::max(x, int(box.width) - 1 - x);

      if (mirror <= inner.solid) {
        const int next = std::min(to, inner.solid + 1);
        if (filled) canvas.fillRect(box.x + x, y, next - x, 1, shape.fillColor);
        x = next;
        continue;
      }

      if (mirror <= outer.solid && mirror >= inner.end) {
        const int next = std::min(to, x < cx ? int(box.width) - inner.end : outer.solid + 1);
        canvas.fillRect(box.x + x, y, next - x, 1, shape.strokeColor);
        x = next;
        continue;
      }

      const float distance = fabsf(float(x) - cx);
      const int a = outer.coverage(distance);
      const int b = stroke ? inner.coverage(distance) : a;

      if (a && (filled || a != b)) {
        const uint16_t bg = canvas.readPixel(box.x + x, y);
        canvas.drawPixel(box.x + x, y, ellipseColor(bg, shape.strokeColor, filled ? shape.fillColor : bg, a, b));
      }

      ++x;
    }
  }
}

} } } // namespace nice_gfx::htmlui::detail
