<p align="center">
  <img src="logo.png" alt="nice gfx logo" width="480">
</p>

[English](README.md) | [简体中文](README_ZH.md)

# NICE_GFX

NICE_GFX is an Arduino / ESP-IDF graphics library for color displays, monochrome displays, and e-paper. Display objects receive pins and configuration through their constructors and provide drawing primitives, UTF-8 text, off-screen Sprites, touch input, and partial updates. Selected platforms accelerate transfers with DMA or PIO.

The companion NICE GFX Studio compiles a supported subset of HTML/CSS into native C++ resources in `ui.h`. The runtime handles components, input, animation, routing, and tiled rendering. Application code manages data, callbacks, and hardware operations.

- [Quick start](#quick-start)
- [Displays and platforms](#displays-and-platforms)
  - [Platform code and integration](#platform-code-and-integration)
- [Fonts and Sprites](#fonts-and-sprites)
- [Designer UIs](#designer-uis)
- [Resource requirements](#resource-requirements)
- [Documentation and examples](#documentation-and-examples)
- [Source layout](#source-layout)
- [License and attribution](#license-and-attribution)

ESP32 builds require ESP-IDF 6.1.1 or newer. Arduino builds also require Arduino-ESP32 4.0.0 or newer.

## Quick start

### Arduino

1. Place the `NICE_GFX` folder in your Arduino sketchbook's `libraries/` directory and install the Arduino core for your board.
2. Open [Hello_Display](examples/01_Basics/Hello_Display/Hello_Display.ino) from the IDE's Examples menu.
3. Check the default display and wiring. To customize this sketch, copy [ExampleBoard.h](src/Display/Presets/ExampleBoard.h) into its `Hardware.h` and adjust the pins, rotation, and backlight. Compile and upload.

Next, try [Basic_Shapes](examples/02_Graphics/Basic_Shapes/Basic_Shapes.ino), [Display_Color_Bars](examples/09_Diagnostics/Display_Color_Bars/Display_Color_Bars.ino), and [Sprite_Basics](examples/05_Sprites/Sprite_Basics/Sprite_Basics.ino). The [example guide](examples/README.md) covers wiring and additional dependencies; the [catalog](examples/CATALOG.md) lists the available sketches.

This minimal sketch uses a classic ESP32 and an SPI ILI9341. Adjust the pins for your wiring:

```cpp
#include <NICE_GFX.h>

// CS, DC, RST, SCK, MOSI, MISO
ILI9341_240x320_SPI gfx(5, 2, 4, 18, 23, 19);

void setup() {
  if (!gfx.begin()) return;
  gfx.fillScreen(GFX_BLACK);
  gfx.setTextColor(GFX_WHITE, GFX_BLACK);
  gfx.drawString("Hello NICE_GFX", 8, 8);
}

void loop() {}
```

Use `gfx.displayInfo()` to query the controller, dimensions, pins, and bus, and `gfx.lastError()` to inspect initialization or transfer errors. `gfx.asynchronous()` reports the current object's asynchronous transfer capability. On supported backends, `initDMA()` enables asynchronous image submission, `wait()` waits for accepted transfers, and `deInitDMA()` drains and disables that mode.

### ESP-IDF

Add this library under your project's `components/nice_gfx/` directory, or point `EXTRA_COMPONENT_DIRS` at the library directory. Use a C++ source file with an `extern "C" void app_main()` entry point and declare the library component in the app component's `REQUIRES` list. The [component CMake file](CMakeLists.txt) selects the native ESP32 backend and C++17. See the [ESP-IDF example projects](https://github.com/ailyProject/nice-gfx-idf-examples) for SDK versions, target selection, wiring, and build commands.

Set `NICE_GFX_BUILD_PROFILE` in the CMake project or pass it to `idf.py` using `-D`.

| Profile | Default sources |
| --- | --- |
| `full` (default) | Graphics, bundled fonts, and compiled UI |
| `graphics` | Graphics and bundled fonts |
| `minimal` | Graphics |

Use `NICE_GFX_ENABLE_UI` or `NICE_GFX_ENABLE_FONTS` to override a profile's defaults. With bundled fonts enabled, `NICE_GFX_FONT_SOURCES` accepts a CMake list of names from [Builtin.h](src/Fonts/Builtin.h). Set it to `NONE` to omit all bundled font sources.

## Displays and platforms

Choose a preset that matches the controller, resolution, interface, and module wiring:

| Display family | Configuration reference |
| --- | --- |
| Color SPI, software SPI, QSPI, and parallel displays | [Display aliases](src/Display/Presets/DisplayAliases.h) and [controller drivers](src/Drivers/Display) |
| RGB, MIPI, and continuous-scan QSPI displays | [Video aliases](src/Display/Presets/VideoAliases.h) |
| Monochrome displays and u8g2 configurations | [u8g2 presets](src/Display/Presets/U8g2.h) and [display catalog](src/Display/Presets/u8g2-displays.json) |
| Native e-paper | [E-paper presets](src/Display/Presets/NativeEpaper.h) and [Seeed product status](src/Display/Presets/seeed-epaper-displays.json) |
| Integrated boards | [Board presets](src/Display/Presets/BoardPresets.h) |

Use `nice_gfx::OjOjoyDisplay` or `nice_gfx::WioTerminalDisplay` for the corresponding board's fixed wiring. For a CH13613 wired to your own GPIOs, use `nice_gfx::CH13613_480x480_QSPI` and pass the pins. `nice_gfx::SeeedXiao096_80x160_SPI` takes your SPI pins and uses the Seeed 0.96-inch module's initialization and rotation offsets. Its original name `ST7789_80x160_SPI` selects the same module.

For board presets, `BoardSupport::Ready` means the library provides an implementation. The display type's `available` constant checks the build target. Call `beginChecked()` to get the hardware initialization result.

Use `BoardPresetTraits<Id>::defaults()` for compile-time wiring. Include `<Display/Presets/BoardCatalog.h>` for a standalone catalog lookup with `findBoardPreset(id)` or `boardPresetAt(index)`. When adding a preset, append its numeric slot and wiring to [BoardEntries.inc](src/Display/Presets/detail/BoardEntries.inc), add its [description](src/Display/Presets/detail/BoardDescriptions.inc), and define its construction in [BoardPresets.h](src/Display/Presets/BoardPresets.h).

| P4 build target | Silicon revision | Arduino Chip Variant | Compile-time flag |
| --- | --- | --- | --- |
| ESP32P4-OLD | Before 3.00 | `ChipVariant=prev3` | `NICE_GFX_TARGET_ESP32P4_OLD` |
| ESP32P4X | 3.00 or newer | `ChipVariant=postv3` | `NICE_GFX_TARGET_ESP32P4X` |

Both builds use the SDK target `esp32p4`. The flags reflect the SDK's configured minimum silicon revision. A build with an unknown revision sets both flags to zero. The JC1060 V3 and ESP32-P4X-C5-Function-EV-Board presets require ESP32P4X. The ESP-Mosaico preset requires the ESP32-S31 Arduino variant `esp_mosaico`.

Touch drivers include XPT2046, CST816, FT6x36, GT911, GT1151, and four-wire resistive input. See the [touch drivers](src/Drivers/Touch), [capacitive touch example](examples/waveshare/Vendor_Capacitive_Touch/Vendor_Capacitive_Touch.ino), and [XPT2046 calibration example](examples/06_Touch/Touch_calibrate/Touch_calibrate.ino).

| Platform | Available backends |
| --- | --- |
| ESP32 family | SPI / QSPI, software SPI, GPIO parallel, and DMA where supported; RGB, MIPI, and scanout depend on the target's peripherals |
| ESP8266 | Core SPI, software SPI, and GPIO parallel with synchronous transfers |
| STM32 | Core SPI, software SPI, GPIO parallel, and DMA on selected families and SPI instances |
| RP2040 / RP2350 with Arduino-Pico | PIO SPI, native SPI DMA, PIO/GPIO parallel, and software SPI |
| RP2040 with Arduino mbed | Core SPI, software SPI, and GPIO parallel with synchronous transfers |
| AVR, SAMD, and Renesas | Arduino SPI / GPIO paths, subject to the core, available pins, and memory |
| CI13XX / CI130X | I2C, core software SPI, and GPIO parallel; see the [platform notes](src/Platform/CI13XX/README.md) |
| Other Arduino cores | Generic SPI / GPIO paths; compile and validate for the chosen core |

Display power, timing, color order, and pins must match the actual module. For e-paper, check protocol implementation and hardware validation status in the product catalog. The [refresh example](examples/09_Diagnostics/EpaperRefresh/README.md) shows how to advance refreshes with `pollDisplay()`; transfer completion through `wait()` does not imply that the panel's optical refresh has finished.

On ESP32P4X with ESP-IDF 6.1.1, the stock RGB565 preset for the ESP32-P4X-C5-Function-EV-Board requests three framebuffers. Pin the display task to core 1. If allocation fails, the preset retries with two buffers. Check `copyStats().framebufferCount` for the actual count.

Use a [MIPI viewport](src/Platform/ESP32/Video/MipiViewportBackend.h) to position a smaller canvas on a panel. It maps dirty rectangles to the native framebuffer and preserves its row stride. The P4 portrait compositor can cache a third rotated page when PSRAM allows. It checks page revisions before reuse and keeps two pages when memory is tight.

### Platform code and integration

[Common](src/Platform/Common) holds the shared DMA buffer, rendering backend selection and software fallback. [ESP32](src/Platform/ESP32) keeps SDK version and capability checks at the top level.

| ESP32 directory | Responsibility |
| --- | --- |
| [Bus](src/Platform/ESP32/Bus) | SPI, QSPI, continuous QSPI scanout and board I²C |
| [Video](src/Platform/ESP32/Video) | RGB and MIPI panels, frame updates, pixel transfers, rotation and viewports |
| [Presentation](src/Platform/ESP32/Presentation) | Framebuffer ownership, staging and presentation order |
| [Acceleration](src/Platform/ESP32/Acceleration) | RGB565 copying, blending and scaling with PPA, DMA2D and CPU paths |
| [Composition](src/Platform/ESP32/Composition) | Portrait rendering, cached pages and transitions |
| [Memory](src/Platform/ESP32/Memory) | UI allocations, flash encryption checks and image caching |
| [Input](src/Platform/ESP32/Input) | Touch polling |
| [Workers](src/Platform/ESP32/Workers) | Parallel row processing |

Existing `Platform/ESP32/*.h` includes still work. Arduino and the supplied CMake component discover sources recursively. If your build lists sources explicitly, include all `.cpp` files in `Bus/` and `Video/` once. The video transport now spans `Esp32Video.cpp`, `Esp32Rgb.cpp`, `Esp32Mipi.cpp`, `MipiFrame.cpp` and `VideoCopy.cpp`.

ESP32 SPI and QSPI treat `chunkBytes` as an upper bound and round the driver's transfer limit down to a multiple of 4 bytes. With ESP-IDF 6.1.1, the maximum is 32768 bytes on ESP32 and S3, or 32764 bytes on P4 and S31. Pixel boundaries can further reduce each chunk. `stagingBytes()` reports the size of one allocated staging buffer after `begin()`. DMA data loss returns `Status::IoError`. Check `wait()` after asynchronous transfers.

For buses using [BufferedDmaBus](src/Platform/Common/BufferedDmaBus.h), check `wait()` before `end()`. A transfer error stays available until the bus closes. A subsequent `begin()` can use either DMA or synchronous transfers. For direct RGB or MIPI transport use, call `shutdown()` to check for cleanup errors. Keep the transport and callback data alive and retry on failure. `end()` and destruction wait for panel deletion and can block if the driver keeps failing.

Use one task to initialize, draw with and destroy [P4MipiScaledPresentation](src/Platform/ESP32/Video/P4MipiScaledPresentation.h). After a successful `acquire()`, call `submit()` or `cancel()` and stop using the scene buffer. Destruction waits for outstanding scaling and stops the presentation worker.

### LCD backlight and brightness

For an external LCD with a BL control input, call `gfx.setBacklightPin(pin, activeHigh)` before controlling the backlight. This records the GPIO and its polarity. The default is active high. Pass `false` for an active-low input. A board preset with a backlight GPIO supplies both settings automatically during `begin()`.

After the display starts, `gfx.setBrightness(level)` takes an 8-bit level from 0 (off) to 255 (full). `gfx.setBacklight(false)` temporarily switches the light off. `gfx.setBacklight(true)` restores the saved level, initially 255. Calling `setBrightness()` while the switch is off changes the level for the next time it is turned on.

This `setup()` sequence uses the Arduino ESP32 display from the quick start with its BL control input connected to GPIO 25.

```cpp
using nice_gfx::Status;
if (gfx.setBacklightPin(25) != Status::Ok) return;
if (!gfx.begin()) return;
if (gfx.setBrightness(128) != Status::Ok) return;
if (gfx.setBacklight(false) != Status::Ok) return;
delay(1000);
if (gfx.setBacklight(true) != Status::Ok) return;  // Restores 128.
```

On Arduino, intermediate levels (1–254) require a pin the board core supports for PWM. Cores using `analogWrite()` expect an 8-bit write range, except ESP8266, which uses its core's default range.

On native ESP-IDF, call `gfx.configureBacklightPwm(channel, timer)` with an LEDC channel and timer reserved for the backlight and check the return value. The first intermediate level starts 8-bit PWM at 5 kHz. On/off switching alone requires no LEDC configuration.

Backlight and brightness calls return `Status::NotInitialized` before display initialization. Once initialized, they return `Status::Unsupported` for a missing backlight pin or an unsupported level. Binding an invalid pin returns `Status::InvalidArgument`. Changing an existing pin binding or its polarity returns `Status::Busy`.

On supported monochrome controllers, `gfx.setContrast()` adjusts panel contrast. The ESP32-S31 RGB portrait backend's `setSoftwareBrightness(percent)` dims pixel colors on the next frame. The RGB565 dimming table used in rotated composition takes 256 bytes on the stack and requires no heap allocation.

## Fonts and Sprites

Displays and Sprites start with `GfxMonoLatin16`, the printable ASCII and degree-sign subset of Source Han Mono. Other faces, including the Chinese monospaced sans `GfxMonoSansCN`, are available in the optional `nice_gfx_fonts` library. See the [font guide](FONTS.md).

Select fonts independently for the display and each Sprite with `setFont()`. Text uses UTF-8, and `setTextSize(1..7)` applies integer scaling. `setFont(nullptr)` clears the selection. ESP-IDF builds that explicitly omit bundled fonts start without a font.

`GFX_Sprite` provides 1/4/8/16-bit off-screen canvases. With `gfx` already initialized:

```cpp
GFX_Sprite sprite(&gfx);
sprite.setColorDepth(16);
if (sprite.createSprite(120, 48)) {
  sprite.fillSprite(GFX_BLACK);
  sprite.setTextColor(GFX_WHITE, GFX_BLACK);
  sprite.drawString("Ready", 4, 4);
  sprite.pushSprite(8, 8);
  gfx.wait();
}
```

Check allocation results and budget memory for the canvas dimensions and color depth. See [Graphics/Sprite.h](src/Graphics/Sprite.h) for the interface.

## Designer UIs

NICE GFX Studio exports pages, components, themes, routing, and hardware configuration. The generated `ui.h` runs in a native `nice_gfx::htmlui::View`.

1. Configure the display, resolution, rotation, and touch or physical buttons in the designer.
2. Create pages and components, give application-accessed elements stable IDs, and declare event actions.
3. Export a complete project and add application state and callbacks.
4. Call the generated `pollUi()` continuously and update the active page with methods such as `setText()`, `setValue()`, and `setImage()`.

The runtime supports buttons, sliders, input fields, an automatic keyboard, gauges, charts, images, scrolling, focus, navigation, and animations. Touch and physical keys use the same event system. Application code retains business data across page changes.

Keep generated resources, adapters, and the runtime compatible. The resource version is defined by `ResourceVersion` in [UI/Compiled.h](src/UI/Compiled.h) and checked by generated headers. See [GfxTouchDemo](examples/seeed/GfxTouchDemo/README.md) for a complete integration and the [UI runtime guide](src/UI/README.md) for rendering, input, ownership, and motion APIs.

## Resource requirements

### ESP32-P4 with ESP-IDF 6.1.1

The following P4 optimizations target ESP-IDF 6.1.1. The CMake component declares its SDK dependencies.

| Feature | Requirements |
| --- | --- |
| System panel cache, blending and movement | On supported P4 configurations, forward `composeOpaqueFrame` through any fullscreen viewport backend, supply an extra RGB565 cache and call `View::enableSystemPanelComposition(true)`. |
| RGB565 DMA2D copies, PPA blends and fills | The backend checks memory type, alignment, encryption and buffer ownership. Support for odd coordinates and widths depends on the operation. |
| MIPI partial frame inheritance, prefetch and native presentation | The path depends on framebuffer count and backend capabilities. Enable prefetch separately with `NICE_GFX_P4_MIPI_INHERIT_PREFETCH`. Native IDF builds delegate cache writeback to the SDK for recognized DPI driver sources and perform it explicitly otherwise. |
| JPEG and PJPG buffers | Compiled two-plane PJPG assets can skip clearing aligned output buffers when decoding overwrites the entire allocation. Compressed P4 input still uses the decoder's DMA staging buffer. |
| Layout, text, outlines, charts and staging | On ESP32P4X, set `NICE_GFX_P4_PERFORMANCE_PROFILE=1` across the entire firmware to enable geometry and text caches, faster outlines, native staging and presentation. Budget extra memory for these features. |

### Memory and scheduling

| Resource | Usage guidance |
| --- | --- |
| Native designer UI | Requires a complete C++ standard library and enough dynamic memory; use basic drawing interfaces on AVR |
| RGB565 framebuffer | Pixel storage is width × height × 2 bytes; double buffering doubles this storage |
| RP2040 / RP2350 16-bit PIO | RGB666 and RGB888 use an extra 3 KiB for byte expansion. Switching to RGB565 or closing the bus frees it. Check `setPixelFormat()` for `Status::NoMemory`. |
| Sprites, images, and caches | Check allocations and allow for old images and in-flight frames to coexist during updates |
| Asynchronous transfers | Retain buffers for the lifetime required by the interface and wait before reusing them |
| Multitasking | Serialize access to a shared display object and View; `startWrite()/endWrite()` group drawing operations |
| UI scheduling | Keep processing input and `tick()/pollUi()`; move lengthy work to a state machine or background task |
| External resources | Install the decoding, storage, network, and sensor dependencies used by the chosen example |

UI rendering uses tiles and configurable caches. Use `runtimeStats()`, `memoryStats()`, and actual transfer measurements to assess a page's memory and refresh budget.

## Documentation and examples

| Reference | Contents |
| --- | --- |
| [Example guide](examples/README.md) and [catalog](examples/CATALOG.md) | Sketch selection, wiring, and dependencies |
| [Font guide](src/Fonts/README.md) | Font selection, coverage, and subsets |
| [UI runtime](src/UI/README.md) | Resources, rendering, input, navigation, and animation |
| [GfxTouchDemo](examples/seeed/GfxTouchDemo/README.md) | Designer project, generated resources, and event callbacks |
| [DynamicImageDemo](examples/openjumper/DynamicImageDemo/README.md) | Runtime image updates and ownership |
| [MonochromeMenu](examples/07_UI/MonochromeMenu/README.md) | Monochrome drawing and key-driven menus |
| [EpaperRefresh](examples/09_Diagnostics/EpaperRefresh/README.md) | E-paper initialization and refresh scheduling |
| [Graphics_Benchmark](examples/10_Performance/Graphics_Benchmark/README.md) | Drawing and transfer benchmarks |

## Source layout

| Path | Responsibility |
| --- | --- |
| `src/NICE_GFX.h` | Convenience entry point for graphics, Sprites, fonts, touch, and display presets |
| `src/Core/`, `src/Graphics/` | Shared types, drawing, text, Sprites, and tiled canvases |
| `src/Display/` | Display objects, panels, transfer and refresh abstractions, and presets |
| `src/Drivers/` | Display and touch controller implementations |
| [`src/Platform/`](src/Platform) | Shared backends, buses, video, presentation, acceleration and platform services |
| [`tests/Platform/`](tests/Platform) | Host tests for [ESP32 SPI DMA and solid fills](tests/Platform/esp32_spi.cpp), [DMA restart, software fallback and RGB565 dimming](tests/Platform/platform.cpp) |
| `src/Fonts/` | Font declarations, decoding, glyph data, and licenses |
| `src/UI/` | Compiled resources, View, components, input, routing, and rendering |
| `examples/` | Arduino sketches and board-specific instructions |

Arduino sketches should include `<NICE_GFX.h>` before generated headers so the build tools can discover the installed library. C++ and ESP-IDF projects can include module headers such as `<Graphics/Gfx.h>`, `<Graphics/Sprite.h>`, `<Fonts/Builtin.h>`, and `<UI/View.h>` directly.

## License and attribution

Original NICE_GFX code is licensed under the [Apache License 2.0](LICENSE). It is free to use, modify and distribute in commercial and noncommercial projects, including closed-source applications, subject to that license. No library royalty or NICE GFX Studio subscription is required.

When redistributing covered source, firmware or derived works, provide the license, preserve applicable copyright and modification notices, and reproduce relevant [NOTICE](NOTICE) attributions as required by Apache-2.0 section 4. They can be supplied in an accompanying NOTICE file, source/documentation, or an appropriate legal-notices display as the license permits. We appreciate a public acknowledgment such as **“This product uses the nice gfx graphics library”** with a [project link](https://github.com/ailyProject/nice-gfx); website promotion, chip-vendor first recommendation and separate commercial approval are not license conditions.

NICE GFX Studio and its AI design services are separately licensed commercial products. Paying for the designer is not a condition of using this runtime. Exported applications can continue to run and be commercially distributed after a designer subscription ends; any copied runtime, fonts, icons and other third-party materials retain their respective licenses.

The graphics core builds without TFT_eSPI or Adafruit_GFX. Several legacy sketches retain [Bodmer and Adafruit attributions](THIRD_PARTY_NOTICES.md#scope-of-the-graphics-attribution-record). Bundled third-party code and assets retain their own terms. See the [third-party notices](THIRD_PARTY_NOTICES.md), [font licenses](src/Fonts/licenses) and [icon license](src/Graphics/LICENSE-Font-Awesome.txt). Permissions for some example images and sketches remain unconfirmed.
