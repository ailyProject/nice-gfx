#pragma once
#include <cstddef>
#include <cstdint>

namespace nice_gfx {
struct ViewportPoint { int32_t x, y; };

// Map a logical RGB565 canvas into a rectangle of the physical framebuffer.
// Rotation is clockwise. Touch and scanout sample identical integer coordinates.
template<int32_t CanvasWidth, int32_t CanvasHeight, int32_t PanelWidth, int32_t PanelHeight,
         bool Clockwise = false, int32_t Left = 0, int32_t Top = 0,
         int32_t OutputWidth = PanelWidth, int32_t OutputHeight = PanelHeight>
struct DisplayViewport {
  static_assert(CanvasWidth > 0 && CanvasWidth <= 32767 && CanvasHeight > 0 && CanvasHeight <= 32767, "canvas size");
  static_assert(PanelWidth > 0 && PanelWidth <= 32767 && PanelHeight > 0 && PanelHeight <= 32767, "panel size");
  static_assert(OutputWidth > 0 && OutputHeight > 0 && Left >= 0 && Top >= 0 &&
                Left <= PanelWidth - OutputWidth && Top <= PanelHeight - OutputHeight, "viewport outside panel");
  static constexpr int Width = CanvasWidth, Height = CanvasHeight;
  static constexpr bool contains(int x, int y) {
    return x >= Left && x < Left + OutputWidth && y >= Top && y < Top + OutputHeight;
  }
  // Call contains() first for input that can fall in the letterbox.
  static constexpr ViewportPoint toLogical(int x, int y) {
    if (Clockwise) return {(y-Top)*CanvasWidth/OutputHeight, CanvasHeight-1-(x-Left)*CanvasHeight/OutputWidth};
    return {(x-Left)*CanvasWidth/OutputWidth, (y-Top)*CanvasHeight/OutputHeight};
  }
 private:
  // Nearest displayed sample for a logical pixel. Choose the first match when enlarged.
  static constexpr int32_t physicalIndex(int32_t logical, int32_t canvas, int32_t output) {
    const int32_t next=(logical*output+canvas-1)/canvas;
    if (output>=canvas || next<=0) return next;
    if (next>=output) return output-1;
    const int32_t prev=next-1;
    return logical-prev*canvas/output < next*canvas/output-logical ? prev : next;
  }
 public:
  static constexpr ViewportPoint toPhysical(int x, int y) {
    if (Clockwise) return {Left+physicalIndex(CanvasHeight-1-y,CanvasHeight,OutputWidth),
                           Top+physicalIndex(x,CanvasWidth,OutputHeight)};
    return {Left+physicalIndex(x,CanvasWidth,OutputWidth), Top+physicalIndex(y,CanvasHeight,OutputHeight)};
  }
  static void renderRows(const uint16_t *source, size_t stride, int firstRow, int rows, uint16_t *out) {
    for (int row=firstRow; row<firstRow+rows; ++row) {
      for (int x=0; x<PanelWidth; ++x) {
        if (contains(x,row)) {
          const auto p=toLogical(x,row);
          *out++=source[size_t(p.y)*stride+p.x];
        } else *out++=0;
      }
    }
  }
};
} // namespace nice_gfx
