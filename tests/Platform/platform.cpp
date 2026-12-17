// From the project root, build with c++ -std=c++17 -O2 -Isrc tests/Platform/platform.cpp
// Repeat with -DNICE_GFX_UI_RETAINED_CHART_CPU_CONTEXT=1 to cover the UI policy.
#include "Platform/Common/BufferedDmaBus.h"
#include "Platform/Common/RenderBackend.h"
#include "Platform/ESP32/Composition/RotatedRgb565Composition.h"
#include "Platform/ESP32/RotatedRgb565Composition.h"  // Legacy include must still work.
#include <cassert>

using namespace nice_gfx;

namespace {
struct MockStream : Transport {
  bool begun_ = false;
  struct { int number = -1; } writeStrobe_;
  PixelFormat format_ = PixelFormat::RGB565;
  unsigned closes = 0;

  Status begin() override { begun_ = true; return Status::Ok; }
  void end() override { begun_ = false; }
  virtual Status start(uint16_t, uint8_t, bool) { return Status::Ok; }
  virtual void finish() { ++closes; }
  Status command(uint8_t, const uint8_t *, size_t) override { return start(0, 8, false); }
  Status pixels(uint8_t, PixelView, bool) override { return start(0, 8, false); }
  Status fill(uint8_t, uint16_t, size_t) override { return start(0, 8, false); }
  void output(int, bool) override {}
  void delayMs(uint32_t) override {}
  Status wait() override { return Status::Ok; }
  bool busy() const override { return false; }
  bool asynchronous() const override { return false; }
};

struct TestBus : BufferedDmaBus<MockStream> {
  bool dma = true;
  Status completion = Status::IoError;
  size_t bytes = 0;
  Status begin() override {
    MockStream::begin();
    return dma ? allocateDmaBuffers(12) : Status::Ok;
  }
  void end() override { releaseDmaBuffers(); MockStream::end(); }
  Status dmaWrite(const uint8_t *data, size_t count) override {
    assert(count <= 12 && count % 2 == 0);
    for (size_t i = 0; i < count; i += 2)
      assert(data[i] == 0xab && data[i + 1] == 0xcd);
    bytes += count;
    return Status::Ok;
  }
  Status dmaPoll() override { return completion; }
};

void testDmaRestart() {
  TestBus bus;
  const uint16_t pixel = 0xabcd;
  assert(bus.begin() == Status::Ok);
  assert(bus.pixels(0x2c, PixelView(&pixel, 1), true) == Status::Ok);
  assert(bus.wait() == Status::IoError);
  assert(bus.setPixelFormat(PixelFormat::RGB565) == Status::IoError);
  bus.end();
  assert(bus.closes == 1);

  bus.dma = false;
  assert(bus.begin() == Status::Ok);
  assert(bus.setPixelFormat(PixelFormat::RGB565) == Status::Ok);
  assert(bus.pixels(0x2c, PixelView(&pixel, 1), false) == Status::Ok);
  bus.end();

  bus.dma = true;
  bus.completion = Status::Ok;
  assert(bus.begin() == Status::Ok);
  bus.bytes = 0;
  assert(bus.fill(0x2c, pixel, 1) == Status::Ok && bus.bytes == 2);
  assert(bus.fill(0x2c, pixel, 13) == Status::Ok && bus.bytes == 28);
  bus.end();
}

void testSoftwareBackend() {
  using namespace platform::render_backend;
  Context context;
  NativeFramebuffer frame;
  uint16_t pixels[] = {1, 2, 3};
  frame.pixels = pixels;
  frame.width = frame.stride = 3;
  frame.height = 1;
  frame.bytes = sizeof(pixels);
  assert(context.blendColorIntoNative(frame, DirtyRect(0, 0, 3, 1), 0, 128) == Status::Unsupported);
  assert(!copyNativePixels(pixels + 1, pixels, 2));
  assert(pixels[0] == 1 && pixels[1] == 2 && pixels[2] == 3);
}

void testDimLut() {
  using namespace platform::detail;
  static_assert(sizeof(Rgb565DimLut) <= 256, "Keep the dim table small enough for the paint task");
  uint16_t source[256], output[256], inPlace[256];
  for (unsigned keep = 0; keep < 256; ++keep) {
    const Rgb565DimLut lut(keep);
    for (unsigned block = 0; block < 65536; block += 256) {
      for (unsigned i = 0; i < 256; ++i) source[i] = inPlace[i] = uint16_t(block + i);
      lut.copy(output, source, 256);
      lut.apply(inPlace, 256);
      for (unsigned i = 0; i < 256; ++i) {
        const unsigned rgb = block + i;
        const unsigned expected = ((rgb >> 11) * keep / 255 << 11) |
                                  (((rgb >> 5) & 63) * keep / 255 << 5) |
                                  ((rgb & 31) * keep / 255);
        assert(source[i] == rgb && output[i] == expected && inPlace[i] == expected);
      }
    }
  }
}
} // namespace

int main() {
  testDmaRestart();
  testSoftwareBackend();
  testDimLut();
}
