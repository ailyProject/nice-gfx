#pragma once
#include <driver/ppa.h>

// Describe an RGB565 SRM transfer. Buffers, client lifetime and completion
// belong to the caller, allowing rendering to overlap a scale.
namespace nice_gfx {
inline ppa_srm_oper_config_t rgb565Scale(const uint16_t* src, int stride, int w, int h,
    uint16_t* dst, size_t bytes, int panelW, int panelH, float scaleX, float scaleY,
    ppa_srm_rotation_angle_t rotation, int offsetX = 0, int offsetY = 0) {
  ppa_srm_oper_config_t op{};
  op.in.buffer = src;
  op.in.pic_w = stride;
  op.in.block_w = w;
  op.in.pic_h = op.in.block_h = h;
  op.in.srm_cm = PPA_SRM_COLOR_MODE_RGB565;
  op.out.buffer = dst;
  op.out.buffer_size = bytes;
  op.out.pic_w = panelW;
  op.out.pic_h = panelH;
  op.out.block_offset_x = offsetX;
  op.out.block_offset_y = offsetY;
  op.out.srm_cm = PPA_SRM_COLOR_MODE_RGB565;
  op.rotation_angle = rotation;
  op.scale_x = scaleX;
  op.scale_y = scaleY;
  return op;
}
}
