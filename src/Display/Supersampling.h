#pragma once

#include "../Graphics/Gfx.h"
#include "Backend.h"

namespace nice_gfx {

// One renderer pixel is one sample. The physical panel only ever receives
// native-size RGB565 windows. The scheduler retains tile ownership until finish.
class SupersampledDisplay final : private Backend {
    Backend &panel;
    const uint16_t sampleWidth, sampleHeight;

    static uint32_t channels(uint16_t c) {
        // Two spare bits after each channel prevent carries between R, G and B.
        return (uint32_t(c) | (uint32_t(c) << 16)) & 0x07e0f81fu;
    }

    static uint16_t resolve(uint16_t a, uint16_t b, uint16_t c, uint16_t d) {
        const uint32_t sum = channels(a) + channels(b) + channels(c) + channels(d);
        const uint32_t rgb = ((sum + 0x00401002u) >> 2) & 0x07e0f81fu;

        return uint16_t(rgb | (rgb >> 16));
    }

    template<bool swap>
    static void reduce(uint16_t *tile, size_t w, size_t h) {
        const auto convert = [](uint16_t p) { return swap ? uint16_t((p >> 8) | (p << 8)) : p; };
        uint16_t *out = tile;

        // A complete 2x2 block is read before the destination overwrites it.
        for (size_t y = 0; y < h; y += 2) {
            const uint16_t *a = tile + y * w;
            const uint16_t *b = a + w;

            for (size_t x = 0; x < w; x += 2) {
                const uint16_t c = resolve(convert(a[x]), convert(a[x+1]), convert(b[x]), convert(b[x+1]));
                *out++ = convert(c);
            }
        }
    }

    Status flushTile(int32_t x, int32_t y, uint16_t *tile, size_t w, size_t h, PixelOrder order) override {
        if ((x | y | w | h) & 1) return Status::InvalidArgument;

        const uint16_t one = 1;
        const bool littleEndian = *reinterpret_cast<const uint8_t *>(&one) == 1;
        if (order == PixelOrder::Wire && littleEndian) reduce<true>(tile, w, h);
        else reduce<false>(tile, w, h);

        return panel.flush(x/2, y/2, PixelView(tile, w/2, h/2, w/2, order), true);
    }

    Status beginFrame(const DirtyRect *dirty, size_t count) override {
        // View and its refresh scheduler support at most 16 pending regions.
        DirtyRect native[16];
        if (count > 16) return Status::InvalidArgument;

        for (size_t i = 0; i < count; ++i) {
            const auto &r = dirty[i];
            native[i] = DirtyRect(r.x/2, r.y/2, r.width/2, r.height/2);
        }
        return panel.beginFrame(native, count);
    }

    uint16_t width() const override { return sampleWidth; }
    uint16_t height() const override { return sampleHeight; }
    uint8_t windowAlignmentX() const override { return panel.windowAlignmentX() * 2; }
    uint8_t windowAlignmentY() const override { return panel.windowAlignmentY() * 2; }
    uint8_t rotation() const override { return panel.rotation(); }
    DisplayCapabilities capabilities() const override { return panel.capabilities(); }
    bool ready() const override {
        return panel.ready() && panel.width() * 2 == width() && panel.height() * 2 == height();
    }

    bool asynchronous() const override { return panel.asynchronous(); }
    bool busy() const override { return panel.busy(); }
    bool refreshBusy() const override { return panel.refreshBusy(); }
    bool frameOpen() const override { return panel.frameOpen(); }
    Status poll(uint32_t now) override { return panel.poll(now); }
    Status status() const override { return panel.status(); }
    Status finish() override { return panel.finish(); }
    Status commitFrame() override { return panel.commitFrame(); }
    Status abortFrame() override { return panel.abortFrame(); }

    // The physical display owns initialization, rotation and stream writes.
    Status begin() override { return ready() ? Status::Ok : Status::NotInitialized; }
    void end() override {}
    Status setRotation(uint8_t) override { return Status::Unsupported; }
    Status window(int32_t, int32_t, int32_t, int32_t) override { return Status::Unsupported; }
    Status pixels(PixelView, bool) override { return Status::Unsupported; }
    Status fill(uint16_t, uint32_t) override { return Status::Unsupported; }

    struct Surface : NICE_GFX {
        explicit Surface(Backend &target) : NICE_GFX(target) {}
    };

public:
    Surface surface;

    // Use the final rotated size. Hardware setup may run after global UI construction.
    SupersampledDisplay(NICE_GFX &target, uint16_t width, uint16_t height)
        : panel(*detail::DisplayAccess::panel(target)), sampleWidth(width * 2),
          sampleHeight(height * 2), surface(*this) {}
};

} // namespace nice_gfx
