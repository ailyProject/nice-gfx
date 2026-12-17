#pragma once
#include "../../Platform/ESP32/Video/Esp32Video.h"
#if defined(CONFIG_IDF_TARGET_ESP32P4) && SOC_MIPI_DSI_SUPPORTED
#include "detail/Osptek430Commands.h"

namespace nice_gfx {
// YDP430BT009-V1 on the OSPTEK reference adapter. Reset and backlight are external.
struct Osptek430St7102 {
    static constexpr int NativeWidth = 480, NativeHeight = 800;
    static nice_gfx::MipiConfig configuration() {
        nice_gfx::MipiConfig cfg;
        cfg.controller = VideoController::ST7102;
        cfg.dsi.num_data_lanes = 2;
        cfg.dsi.lane_bit_rate_mbps = 820;
        cfg.ldo.chan_id = 3;
        cfg.ldo.voltage_mv = 2500;
        cfg.dpi.dpi_clock_freq_mhz = 37.8f;
        auto& t = cfg.dpi.video_timing;
        t.h_size = NativeWidth;
        t.v_size = NativeHeight;
        t.hsync_back_porch = t.hsync_front_porch = 40;
        t.hsync_pulse_width = t.vsync_pulse_width = 2;
        t.vsync_back_porch = 10;
        t.vsync_front_porch = 310;
        cfg.init = {osptek430::init, sizeof(osptek430::init)/sizeof(osptek430::init[0])};
        return cfg;
    }
};
}  // namespace nice_gfx
#endif
