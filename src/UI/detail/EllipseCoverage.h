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

// Resolve four subrows in bounded strips. Only edge pixels read the actual
// backdrop. Fully covered interiors remain horizontal spans.
template<class Canvas>
void paintSmoothPolygon(Canvas &canvas, const shape_raster::Point *points, int count,
                        Rect clip, uint16_t color) {
  float crossing[64];
  constexpr int strip = 128;

  for (int y = clip.y; y < clip.y + clip.height; ++y) {
    for (int left = clip.x; left < clip.x + clip.width; left += strip) {
      const int width = std::min<int>(strip, clip.x + clip.width - left);
      uint8_t coverage[strip] = {};

      for (int sample = 0; sample < 4; ++sample) {
        const float row = y + (2 * sample - 3) * 0.125f;
        const int n = shape_raster::Raster<Canvas>::crossings(points, count, row, crossing);
        for (int i = 0; i + 1 < n; i += 2) {
          const auto edge = [&](float x) {
            return int(std::max(0.f, std::min(float(width), x - left + 0.5f)) * 16 + 0.5f);
          };
          const int end = edge(crossing[i+1]);
          for (int x = edge(crossing[i]); x < end; ) {
            const int next = std::min(end, (x | 15) + 1);
            coverage[x >> 4] += uint8_t(next - x);
            x = next;
          }
        }
      }

      for (int x = 0; x < width; ) {
        const int start = x;
        const int value = coverage[x++];
        if (!value) continue;
        if (value == 64) {
          while (x < width && coverage[x] == 64) ++x;
          canvas.fillRect(left + start, y, x - start, 1, color);
        } else {
          const uint16_t bg = canvas.readPixel(left + start, y);
          canvas.drawPixel(left + start, y, ellipseColor(bg, color, color, (value * 15 + 32) / 64, 0));
        }
      }
    }
  }
}

template<class Canvas>
void paintSmoothPath(Canvas &canvas, const ShapeDesc &shape, Rect box, Rect clip) {
  clip = shape_raster::intersection(box, clip);
  if (clip.width <= 0 || clip.height <= 0) return;

  const int stroke = (shape.flags & ShapeStroke) ? shape.strokeWidth : 0;
  const float x = std::min(stroke, int(box.width - 1)) * 0.5f;
  const float y = std::min(stroke, int(box.height - 1)) * 0.5f;
  shape_raster::Point points[64];
  shape_raster::mapPoints(shape, points, box.x + x, box.y + y, box.width - 1 - 2*x, box.height - 1 - 2*y);

  const bool closed = shape.type == ShapeType::Polygon;
  if (closed && (shape.flags & ShapeFill)) paintSmoothPolygon(canvas, points, shape.count, clip, shape.fillColor);
  if (!stroke) return;

  for (int i = 1; i < shape.count + int(closed); ++i) {
    const auto a = points[i-1], b = points[i % shape.count];
    if (a.x == b.x || a.y == b.y) {
      const int left = int(floorf(std::min(a.x,b.x) + 0.5f - stroke * 0.5f));
      const int top = int(floorf(std::min(a.y,b.y) + 0.5f - stroke * 0.5f));
      const Rect line{left, top, int(roundf(fabsf(b.x-a.x))) + stroke, int(roundf(fabsf(b.y-a.y))) + stroke};
      const auto area = shape_raster::intersection(line,clip);
      if (area.width && area.height) canvas.fillRect(area.x,area.y,area.width,area.height,shape.strokeColor);
    } else {
      canvas.drawWideLine(a.x, a.y, b.x, b.y, stroke, shape.strokeColor);
    }
  }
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

// Pixel centres are at half coordinates relative to the CSS border box.
// The two arcs are concentric. Mix the background, border and interior once,
// including where both arcs pass through a single pixel of a thin outline.
template<class Canvas>
void paintSmoothBox(Canvas &canvas, Rect box, Rect clip, int radius, const uint8_t *radii,
                    int stroke, uint16_t border, uint16_t fill, bool filled = true) {
  clip = shape_raster::intersection(box, clip);
  if (clip.width <= 0 || clip.height <= 0) return;

  const int limit = std::min(box.width, box.height) / 2;
  const int extent = std::min(radius, limit);
  const int right = box.x + box.width;
  const int bottom = box.y + box.height;
  const int band = std::max(stroke, extent);

  for (int y = clip.y; y < clip.y + clip.height; ) {
    const int row = std::min(y - box.y, bottom - y - 1);
    const int rows = row < band ? 1 : std::min(bottom - band, clip.y + clip.height) - y;
    const bool cap = row < stroke || 2 * stroke >= box.width;

    const auto edge = [&](bool left) {
      const int corner = y - box.y < box.height / 2 ? (left ? 0 : 1) : (left ? 3 : 2);
      const int r = radii ? std::min<int>(radii[corner], limit) : extent;

      if (row >= r) {
        if (!cap && stroke) canvas.fillRect(left ? box.x : right - stroke, y, stroke, rows, border);
        return cap ? 0 : stroke;
      }

      const float centre = r - 0.5f;
      const EllipseRow outer(centre, r, r, centre - row);
      const EllipseRow inner = stroke && !cap
        ? EllipseRow(centre, r - stroke, r - stroke, centre - row) : outer;

      const int first = 2 * r - outer.end;
      const int end = 2 * r - 1 - inner.solid;

      for (int i = first; i < end; ++i) {
        const int x = left ? box.x + i : right - 1 - i;
        if (x < clip.x || x >= clip.x + clip.width) continue;

        const int a = outer.coverage(centre - i);
        const int b = cap ? 0 : inner.coverage(centre - i);
        if (!a || (!filled && a == b)) continue;

        const uint16_t bg = canvas.readPixel(x, y);
        canvas.drawPixel(x, y, ellipseColor(bg, border, filled ? fill : bg, a, b));
      }

      return end;
    };

    const int start = box.x + edge(true);
    const int stop = right - edge(false);
    if (stop > start && (filled || cap)) canvas.fillRect(start, y, stop - start, rows, cap ? border : fill);

    y += rows;
  }
}

} } } // namespace nice_gfx::htmlui::detail
