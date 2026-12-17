# Graphics regression tests

Run these checks from the repository root. They use an in-memory Sprite,
a recording display backend and minimal Arduino stubs. A C++17 compiler
is sufficient. The examples below use a POSIX shell and a GCC-compatible
driver. On Windows you can also compile each test with `zig c++`.

```sh
mkdir -p build/graphics
for name in shapes antialias sprite transform text benchmark
do
  c++ -std=c++17 -O2 -Itests/Graphics/stubs -Isrc -Isrc/Graphics \
    src/Graphics/Gfx.cpp src/Graphics/Sprite.cpp \
    src/Display/BacklightOutput.cpp src/Fonts/Mono/GFX_Font_GfxMonoLatin16.cpp \
    "tests/Graphics/$name.cpp" -o "build/graphics/$name" || exit 1
  "build/graphics/$name" || exit 1
done
```

For Clang undefined behavior checks, add `-fsanitize=undefined -fsanitize-trap=all`
to the five correctness tests. Use the regular optimized build for timing.

| Test | Coverage |
| --- | --- |
| shapes | Reference silhouettes, degenerate and clipped geometry, bitmaps, viewport frames and tile consistency |
| antialias | Arc sweep and coverage, diagonal boundaries, extreme coordinates, tiled and translated scenes |
| sprite | Packed rows, double buffers, palettes, byte order, color keys, masks, readback, nested writes and backend errors |
| transform | 6,000 deterministic scroll and copy cases and 1,500 pivot rotations against a pixel reference |
| text | UTF-8, inline icons, baseline and padding, number formatting and overflow |

## ESP32-P4

`P4Graphics/P4Graphics.ino` also checks pixels at all four depths and heap
integrity. An example compile command for a post-v3 board with PSRAM and
16 MiB flash follows. Select the settings that match your board.

```sh
arduino-cli compile --library . \
  --fqbn 'esp32:esp32:esp32p4:ChipVariant=postv3,PSRAM=enabled,FlashSize=16M,USBMode=hwcdc,CDCOnBoot=cdc' \
  --build-property compiler.optimization_flags=-O2 tests/Graphics/P4Graphics
```

The sketch writes results to serial at 115200 baud. A successful run ends
with `P4 END pixels=PASS benchmark=0 heap=PASS`. The benchmark runs entirely
in memory. It does not initialize a panel or measure bus throughput.

## Comparing versions

Both benchmarks use the same [17 scenes](P4Graphics/Bench.h) on a 320 × 240
surface. The three partial scenes use a 32 × 16 clip. The scrolling workload
alternates the horizontal direction and moves down one row. Values are
nanoseconds per operation. Lower is faster.

Keep compiler flags, CPU clock, memory placement, SDK, scene definitions
and board settings constant. Compare medians of several complete runs on
the same device. Avoid compiling other projects during host measurements.
Inspect individual scenes because clipping and color depth change the cost
of each operation.
