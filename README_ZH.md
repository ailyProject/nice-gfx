<p align="center">
  <img src="logo.png" alt="nice gfx logo" width="480">
</p>

[English](README.md) | [简体中文](README_ZH.md)

# NICE_GFX

NICE_GFX 是支持彩色屏、单色显示和电子纸的 Arduino / ESP-IDF 图形库。显示对象在构造时接收引脚与配置，提供图元、UTF-8 文字、离屏 Sprite、触摸和局部刷新；部分平台使用 DMA 或 PIO 加速传输。

配套 NICE GFX Studio 将其支持的 HTML/CSS 子集编译为原生 C++ 资源 `ui.h`。运行库负责组件、输入、动画、路由和分块绘制，应用代码负责数据、回调与硬件操作。

- [快速开始](#快速开始)
- [显示设备与平台](#显示设备与平台)
  - [平台目录与集成](#平台目录与集成)
- [字体与 Sprite](#字体与-sprite)
- [设计器界面](#设计器界面)
- [资源要求](#资源要求)
- [文档与示例](#文档与示例)
- [源码布局](#源码布局)
- [协议与使用声明](#协议与使用声明)

ESP32 构建需要 ESP-IDF 6.1.1 或更高版本。使用 Arduino 时还需要 Arduino-ESP32 4.0.0 或更高版本。

## 快速开始

### Arduino

1. 将 `NICE_GFX` 文件夹放入 Arduino 草图簿的 `libraries/`，安装所用开发板的 Arduino core。
2. 从 IDE 示例菜单打开 [Hello_Display](examples/01_Basics/Hello_Display/Hello_Display.ino)。
3. 核对默认屏幕和接线。如需单独调整该草图，将 [ExampleBoard.h](src/Display/Presets/ExampleBoard.h) 的内容复制到草图内的 `Hardware.h`，修改引脚、旋转和背光后编译上传。

接着可运行 [Basic_Shapes](examples/02_Graphics/Basic_Shapes/Basic_Shapes.ino)、[Display_Color_Bars](examples/09_Diagnostics/Display_Color_Bars/Display_Color_Bars.ino) 与 [Sprite_Basics](examples/05_Sprites/Sprite_Basics/Sprite_Basics.ino)。接线与额外依赖见 [示例说明](examples/README.md)，全部草图见 [示例索引](examples/CATALOG.md)。

下面的最小示例使用 ESP32 经典款与 SPI 接口 ILI9341，引脚须按实际接线修改：

```cpp
#include <NICE_GFX.h>

// CS、DC、RST、SCK、MOSI、MISO
ILI9341_240x320_SPI gfx(5, 2, 4, 18, 23, 19);

void setup() {
  if (!gfx.begin()) return;
  gfx.fillScreen(GFX_BLACK);
  gfx.setTextColor(GFX_WHITE, GFX_BLACK);
  gfx.drawString("Hello NICE_GFX", 8, 8);
}

void loop() {}
```

`gfx.displayInfo()` 查询控制器、尺寸、引脚和总线，`gfx.lastError()` 查询初始化或传输错误，`gfx.asynchronous()` 查询当前对象的异步传输能力。在支持的后端上，`initDMA()` 启用异步图片提交，`wait()` 等待已接收的传输完成，`deInitDMA()` 排空并关闭该模式。

### ESP-IDF

将本库放入工程的 `components/nice_gfx/`，或通过 `EXTRA_COMPONENT_DIRS` 指向本库目录。使用 C++ 源文件和 `extern "C" void app_main()` 入口，并在应用组件的 `REQUIRES` 列表中声明本库组件。[组件 CMake 文件](CMakeLists.txt) 选择原生 ESP32 后端与 C++17。SDK 版本、目标芯片、接线和构建命令见 [ESP-IDF 示例工程](https://github.com/ailyProject/nice-gfx-idf-examples)。

可在 CMake 工程中设置 `NICE_GFX_BUILD_PROFILE`，也可通过 `idf.py` 的 `-D` 参数传入。

| 配置 | 默认编译内容 |
| --- | --- |
| `full`（默认） | 绘图、内置字体和编译型 UI |
| `graphics` | 绘图和内置字体 |
| `minimal` | 绘图 |

可用 `NICE_GFX_ENABLE_UI` 和 `NICE_GFX_ENABLE_FONTS` 覆盖默认值。启用内置字体后，可将 `NICE_GFX_FONT_SOURCES` 设为由 [Builtin.h](src/Fonts/Builtin.h) 中的字体对象名组成的 CMake 列表，或设为 `NONE` 以排除全部内置字模。

## 显示设备与平台

根据控制器、分辨率、接口和模组接线选择预设：

| 显示类型 | 配置入口 |
| --- | --- |
| 彩色 SPI、软件 SPI、QSPI 与并口屏 | [显示别名](src/Display/Presets/DisplayAliases.h) 与 [控制器驱动](src/Drivers/Display) |
| RGB、MIPI 与持续扫描 QSPI 屏 | [视频显示别名](src/Display/Presets/VideoAliases.h) |
| 单色屏与 u8g2 配置 | [u8g2 预设](src/Display/Presets/U8g2.h) 与 [设备目录](src/Display/Presets/u8g2-displays.json) |
| 原生电子纸 | [电子纸预设](src/Display/Presets/NativeEpaper.h) 与 [Seeed 产品状态](src/Display/Presets/seeed-epaper-displays.json) |
| 集成开发板 | [板级预设](src/Display/Presets/BoardPresets.h) |

OJoy 和 Wio Terminal 的固定接线分别使用 `nice_gfx::OjOjoyDisplay` 和 `nice_gfx::WioTerminalDisplay`。自行接线的 CH13613 使用 `nice_gfx::CH13613_480x480_QSPI` 并传入引脚。Seeed 0.96 英寸模组使用 `nice_gfx::SeeedXiao096_80x160_SPI`，可自行指定 SPI 接线，并保留该模组的初始化序列和旋转偏移。旧名 `ST7789_80x160_SPI` 指向同一模组。

板卡目录的 `BoardSupport::Ready` 表示库已实现预设，板类的 `available` 表示当前编译目标符合要求。设备实际初始化的结果由 `beginChecked()` 返回。

需要编译期接线参数时，使用 `BoardPresetTraits<Id>::defaults()`。枚举或查找板卡可单独包含 `<Display/Presets/BoardCatalog.h>`，调用 `boardPresetAt(index)` 或 `findBoardPreset(id)`。新增预设时，在 [BoardEntries.inc](src/Display/Presets/detail/BoardEntries.inc) 末尾追加稳定序号与接线，在[目录说明](src/Display/Presets/detail/BoardDescriptions.inc)中登记板名与构建选项，再在[板类定义](src/Display/Presets/BoardPresets.h)中选择面板和启动方式。

| P4 编译目标 | 芯片修订 | Arduino Chip Variant | 编译期判断 |
| --- | --- | --- | --- |
| ESP32P4-OLD | 低于 3.00 | `ChipVariant=prev3` | `NICE_GFX_TARGET_ESP32P4_OLD` |
| ESP32P4X | 3.00 及以上 | `ChipVariant=postv3` | `NICE_GFX_TARGET_ESP32P4X` |

两类芯片的 SDK target 均为 `esp32p4`。以上宏读取 SDK 配置的最低芯片修订，修订未知时两者均为 0。JC1060 V3 和 ESP32-P4X-C5-Function-EV-Board 预设要求 ESP32P4X。ESP-Mosaico 预设要求 ESP32-S31 的 Arduino 变体 `esp_mosaico`。

触摸驱动包括 XPT2046、CST816、FT6x36、GT911、GT1151 及四线电阻屏。入口见 [触摸驱动目录](src/Drivers/Touch)、[电容触摸示例](examples/waveshare/Vendor_Capacitive_Touch/Vendor_Capacitive_Touch.ino) 和 [XPT2046 校准示例](examples/06_Touch/Touch_calibrate/Touch_calibrate.ino)。

| 平台 | 可用后端 |
| --- | --- |
| ESP32 系列 | SPI / QSPI、软件 SPI、GPIO 并口及相应后端的 DMA；RGB、MIPI 与持续扫描能力取决于目标芯片外设 |
| ESP8266 | core SPI、软件 SPI、GPIO 并口，同步传输 |
| STM32 | core SPI、软件 SPI、GPIO 并口，部分系列与 SPI 实例提供 DMA |
| RP2040 / RP2350，Arduino-Pico core | PIO SPI、原生 SPI DMA、PIO/GPIO 并口、软件 SPI |
| RP2040，Arduino mbed core | core SPI、软件 SPI、GPIO 并口，同步传输 |
| AVR、SAMD、Renesas | Arduino SPI / GPIO 路径，受 core、可用引脚和内存限制 |
| CI13XX / CI130X | I2C、core 软件 SPI、GPIO 并口，见 [平台说明](src/Platform/CI13XX/README.md) |
| 其他 Arduino core | 通用 SPI / GPIO 路径，需针对所选 core 编译验证 |

屏幕电源、时序、色序和引脚应与实际模组匹配。电子纸应先查看产品目录中的协议实现与实屏验证状态。[刷新示例](examples/09_Diagnostics/EpaperRefresh/README.md) 展示如何通过 `pollDisplay()` 推进刷新；`wait()` 完成传输不代表面板的光学刷新已经结束。

ESP32-P4X-C5-Function-EV-Board 的原配 RGB565 预设在 ESP-IDF 6.1.1 的 ESP32P4X 构建上默认请求三缓冲。显示任务应固定在核 1。三缓冲分配失败时，预设会尝试双缓冲。应用可通过 `copyStats().framebufferCount` 确认实际使用的缓冲数量。

固定画布小于面板时，可用 [MIPI 视口](src/Platform/ESP32/Video/MipiViewportBackend.h) 指定画布位置。它把逻辑脏区映射到原生缓冲，保留实际行跨度供竖屏和缓存合成使用。

P4 竖屏合成器在 PSRAM 余量充足时保留第三份旋转后的页面缓存，可同时保留桌面、控制中心和最近使用的页面。缓存以页面像素版本校验，内存不足时继续使用两份缓存。

### 平台目录与集成

[Common](src/Platform/Common) 提供共用 DMA 缓冲、渲染后端选择和软件回退实现。[ESP32](src/Platform/ESP32) 根目录保留 SDK 版本和能力判断。

| ESP32 子目录 | 职责 |
| --- | --- |
| [Bus](src/Platform/ESP32/Bus) | SPI、QSPI、QSPI 持续扫描与板级 I²C |
| [Video](src/Platform/ESP32/Video) | RGB 和 MIPI 面板、帧更新、像素传输、旋转与视口 |
| [Presentation](src/Platform/ESP32/Presentation) | 帧缓冲所有权、绘制暂存与呈现顺序 |
| [Acceleration](src/Platform/ESP32/Acceleration) | RGB565 拷贝、混合与缩放的 PPA、DMA2D 和 CPU 实现 |
| [Composition](src/Platform/ESP32/Composition) | 竖屏绘制、页面缓存与过渡动画 |
| [Memory](src/Platform/ESP32/Memory) | UI 内存分配、Flash 加密检查与图片缓存 |
| [Input](src/Platform/ESP32/Input) | 触摸轮询 |
| [Workers](src/Platform/ESP32/Workers) | 按行并行处理 |

原有 `Platform/ESP32/*.h` 引用仍可用。Arduino 和仓库自带的 CMake 组件会递归查找源文件。手动维护源文件列表的项目需将 `Bus/` 和 `Video/` 下所有 `.cpp` 各编译一次。视频传输实现已拆分到 `Esp32Video.cpp`、`Esp32Rgb.cpp`、`Esp32Mipi.cpp`、`MipiFrame.cpp` 和 `VideoCopy.cpp`。

ESP32 的 SPI 和 QSPI 将 `chunkBytes` 作为单次传输上限，并将驱动允许的最大块大小向下对齐到 4 字节。使用 ESP-IDF 6.1.1 时，经典 ESP32 和 S3 支持 32768 字节的上限，P4 和 S31 的上限为 32764 字节。实际分块还受像素边界限制。`begin()` 后可通过 `stagingBytes()` 查询单个暂存缓冲区的大小。DMA 数据丢失时返回 `Status::IoError`，异步传输请检查 `wait()` 的返回值。

使用 [BufferedDmaBus](src/Platform/Common/BufferedDmaBus.h) 时，在 `end()` 前检查 `wait()` 的返回值。传输错误保留到总线关闭，下次 `begin()` 可重新使用 DMA 或同步传输。直接使用 RGB 或 MIPI 传输对象时，可调用 `shutdown()` 检查释放结果。失败时需保留对象和回调数据并重试。`end()` 和析构会等待面板删除，驱动持续报错时可能阻塞。

请在同一个任务中初始化、使用和销毁 [P4MipiScaledPresentation](src/Platform/ESP32/Video/P4MipiScaledPresentation.h)。`acquire()` 成功后，调用 `submit()` 或 `cancel()` 归还场景缓冲区，随后停止访问该缓冲区。销毁时会等待在途缩放操作完成并停止呈现任务。

### LCD 背光与亮度

外接 LCD 带有 BL 控制端时，先用 `gfx.setBacklightPin(pin, activeHigh)` 指定 GPIO 和有效电平。此调用仅保存配置。默认高电平点亮，低电平点亮的模组请传 `false`。带背光 GPIO 的板级预设会在 `begin()` 时自动配置引脚和极性。

显示初始化成功后，用 `gfx.setBrightness(level)` 调节亮度，范围为 0（熄灭）到 255（全亮）。`gfx.setBacklight(false)` 临时熄灭背光，`gfx.setBacklight(true)` 恢复保存的亮度，初始值为 255。开关关闭期间也可以调用 `setBrightness()` 更改下次开启时的亮度。

以下片段用于上文 Arduino ESP32 示例的 `setup()`，假设模组的 BL 控制端接在 GPIO 25。

```cpp
using nice_gfx::Status;
if (gfx.setBacklightPin(25) != Status::Ok) return;
if (!gfx.begin()) return;
if (gfx.setBrightness(128) != Status::Ok) return;
if (gfx.setBacklight(false) != Status::Ok) return;
delay(1000);
if (gfx.setBacklight(true) != Status::Ok) return;  // 恢复到 128。
```

Arduino 的中间亮度（1–254）需要开发板支持 PWM 的引脚。使用 `analogWrite()` 的平台应设为 8 位写入范围，ESP8266 则保留其 core 默认范围。

原生 ESP-IDF 调光前需调用 `gfx.configureBacklightPwm(channel, timer)` 并检查返回值，传入应用为背光独占的 LEDC 通道和定时器。首次写入中间亮度时才会以 8 位、5 kHz 启用 PWM。仅开关背光无需配置 LEDC。

初始化前调用开关或亮度接口会返回 `Status::NotInitialized`。初始化后，缺少背光引脚或平台无法输出所选亮度时返回 `Status::Unsupported`。绑定无效引脚返回 `Status::InvalidArgument`，更换已绑定的引脚或极性返回 `Status::Busy`。

支持对比度调节的单色控制器可用 `gfx.setContrast()` 调节面板对比度。ESP32-S31 RGB 竖屏后端的 `setSoftwareBrightness(percent)` 会在下一帧调暗像素颜色。旋转合成使用的 RGB565 调光表占用 256 字节栈空间，无需分配堆内存。

## 字体与 Sprite

主库默认使用 `GfxMonoLatin16`（思源等宽英文子集，含可打印 ASCII 和 `°`）。安装 `nice_gfx_fonts` 后，还可按需选用思源等宽黑体简中版 `GfxMonoSansCN` 等字体。详见[字体使用指南](FONTS.md)。

屏幕与每个 Sprite 都自动选用默认字体，也可分别通过 `setFont()` 切换。文字采用 UTF-8，`setTextSize(1..7)` 使用整数倍缩放。`setFont(nullptr)` 清除选择；ESP-IDF 显式排除内置字模时仍从空字体启动。

`GFX_Sprite` 提供 1/4/8/16 位离屏画布。下面片段用于已经初始化的显示对象 `gfx`：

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

检查内存分配结果，并根据画布尺寸和色深预留空间。接口见 [Graphics/Sprite.h](src/Graphics/Sprite.h)。

## 设计器界面

NICE GFX Studio 可导出页面、组件、主题、路由和硬件配置，生成的 `ui.h` 运行于原生 `nice_gfx::htmlui::View`。

1. 在设计器配置屏幕、分辨率、旋转以及触摸或实体按键。
2. 创建页面与组件，给需要业务访问的元素设置稳定 ID，声明事件动作。
3. 导出完整工程，添加应用状态和事件回调。
4. 持续调用生成的 `pollUi()`，通过 `setText()`、`setValue()`、`setImage()` 等方法更新当前页面。

运行库支持按钮、滑块、输入框、自动键盘、仪表、图表、图片、滚动、焦点、导航和动画。触摸与实体按键使用同一事件系统，业务数据由应用代码保存并在切换页面后继续使用。

生成资源、适配器与运行库须保持兼容。资源版本由 [UI/Compiled.h](src/UI/Compiled.h) 中的 `ResourceVersion` 定义，并由生成头文件检查。完整接入方式见 [GfxTouchDemo](examples/seeed/GfxTouchDemo/README.md)，渲染、输入、资源所有权与动效 API 见 [UI 运行库说明](src/UI/README.md)。

### ESP32-P4 旋转 MIPI 屏的纵向列表

使用 `MipiRotatedDisplay` 时，NICE GFX 可以直接在屏幕原生方向上移动相邻帧共有的列表像素，只绘制新露出的行、需要修复的按压区域和内置滚动条。驱动复用现有绘制缓冲区，支持 90°、180° 和 270° 旋转。

对于内容随列表一起移动、底色均匀的页面，在页面显示时调用 `view.setStaticScrollLayer(ui_config::id("list-scroll"))`，将示例 ID 换成项目中的纵向滚动容器 ID。固定侧栏和标题应放在滚动区域之外，区域内可使用内置滚动条。切换页面时登记新容器，或调用 `view.setStaticScrollLayer(0)` 清除声明。发生其他绘制损伤或过渡动画时，运行库会按需重绘。可通过 `view.runtimeStats().verticalScrollReuseFrames` 检查实际复用的帧数。

## 资源要求

### ESP32-P4 与 ESP-IDF 6.1.1

以下 P4 加速路径针对 ESP-IDF 6.1.1。使用 CMake 组件时由库声明 SDK 依赖。

| 功能 | 启用条件 |
| --- | --- |
| 系统面板缓存、背景混合和移动 | 满足 P4 硬件与内存条件时编译。带视口的全屏显示后端需转发 `composeOpaqueFrame`，提供额外的 RGB565 缓存后调用 `View::enableSystemPanelComposition(true)`。 |
| RGB565 DMA2D 矩形拷贝、PPA 混合与填充 | 检查源和目标的内存类型、对齐、加密与缓冲区所有权。奇数坐标或宽度还需所用路径允许奇数区域。 |
| MIPI 局部帧继承、预取与原生呈现 | 原子显示根据缓冲数与后端能力选择路径。预取由 `NICE_GFX_P4_MIPI_INHERIT_PREFETCH` 单独控制。原生 IDF 构建按 DPI 驱动源码指纹选择由 SDK 完成帧提交写回，驱动不同则由库显式写回。 |
| JPEG/PJPG 输出缓冲 | 对齐且解码覆盖整个分配区的编译期双平面 PJPG 可以省去预清零。P4 压缩输入继续使用解码器的 DMA 暂存区。 |
| 布局、文字、轮廓、图表和绘制暂存 | ESP32P4X 可在**整个固件**的编译选项中设置 `NICE_GFX_P4_PERFORMANCE_PROFILE=1`。该配置启用几何与文字缓存、轮廓绘制加速及原生暂存和呈现，按需使用更多内存。 |

### 内存与调度

| 资源 | 使用要求 |
| --- | --- |
| 原生设计器 UI | 需要完整 C++ 标准库和足够的动态内存；AVR 使用基础绘图接口 |
| RGB565 帧缓冲 | 像素存储为宽 × 高 × 2 字节，双缓冲加倍 |
| RP2040 / RP2350 的 16 位 PIO | RGB666 和 RGB888 需要额外 3 KiB 做字节扩展，切换到 RGB565 或关闭总线时释放。切换格式时需检查 `setPixelFormat()` 是否返回 `Status::NoMemory`。 |
| Sprite、图片与缓存 | 检查分配结果，并预留更新时旧图片与在途帧同时占用的内存 |
| 异步传输 | 按接口约定保留缓冲，等待传输完成后再复用 |
| 多任务访问 | 同一显示对象与 View 由应用串行访问；`startWrite()/endWrite()` 用于组织绘制批次 |
| UI 调度 | 持续处理输入与 `tick()/pollUi()`，耗时工作交由状态机或后台任务 |
| 外部资源 | 按所选示例安装解码、存储、网络和传感器等依赖 |

UI 采用分块绘制和可配置缓存。可通过 `runtimeStats()`、`memoryStats()` 与实际传输测量评估页面的内存和刷新预算。

## 文档与示例

| 入口 | 内容 |
| --- | --- |
| [示例说明](examples/README.md) 与 [索引](examples/CATALOG.md) | 草图选择、接线与依赖 |
| [字体使用指南](FONTS.md) | 内置字体、扩展安装、中文示例与旧项目迁移 |
| [UI 运行库](src/UI/README.md) | 资源、渲染、输入、导航与动画 |
| [GfxTouchDemo](examples/seeed/GfxTouchDemo/README.md) | 设计器工程、生成资源与事件回调 |
| [DynamicImageDemo](examples/openjumper/DynamicImageDemo/README.md) | 运行时图片更新与所有权 |
| [MonochromeMenu](examples/07_UI/MonochromeMenu/README.md) | 单色绘图与按键菜单 |
| [EpaperRefresh](examples/09_Diagnostics/EpaperRefresh/README.md) | 电子纸初始化与刷新调度 |
| [Graphics_Benchmark](examples/10_Performance/Graphics_Benchmark/README.md) | 绘图与传输性能测试 |

## 源码布局

| 路径 | 职责 |
| --- | --- |
| `src/NICE_GFX.h` | 图形、Sprite、字体、触摸与显示预设的便捷入口 |
| `src/Core/`、`src/Graphics/` | 公共类型、绘图、文字、Sprite 与分块画布 |
| `src/Display/` | 显示对象、面板、传输与刷新抽象、预设 |
| `src/Drivers/` | 显示与触摸控制器实现 |
| [`src/Platform/`](src/Platform) | 共用后端、总线、视频、帧呈现、硬件加速与平台服务 |
| [`tests/Platform/`](tests/Platform) | [ESP32 SPI DMA 与纯色填充](tests/Platform/esp32_spi.cpp)、[DMA 重启、软件回退和 RGB565 调光](tests/Platform/platform.cpp)的主机回归测试 |
| `src/Fonts/` | 字体声明、解码、字模与许可 |
| `src/UI/` | 编译资源、View、组件、输入、路由与渲染 |
| `examples/` | Arduino 草图 |

Arduino 草图应先包含 `<NICE_GFX.h>`，再包含生成头文件，以便构建工具发现已安装的库。C++ 与 ESP-IDF 工程可直接使用 `<Graphics/Gfx.h>`、`<Graphics/Sprite.h>`、`<Fonts/Builtin.h>`、`<UI/View.h>` 等模块头。

## 协议与使用声明

NICE_GFX 的自有代码采用 [Apache License 2.0](LICENSE)，可免费用于商业及非商业项目，允许修改、集成到闭源应用并分发，须遵守该协议。使用运行库无需支付库版税，也无需购买 NICE GFX Studio。

分发相应源码、固件或衍生作品时，应按 Apache-2.0 第 4 条随附许可，保留适用的版权及修改声明，并保留 [NOTICE](NOTICE) 中适用的归属信息。可按协议放在随附 NOTICE、源码／文档或适当的法律声明界面中。欢迎在官网或产品介绍中注明 **“本产品使用 nice gfx 图形库”** 并附 [项目链接](https://github.com/ailyProject/nice-gfx)；官网推广、芯片厂第一推荐和逐项商用审批均不是取得许可的条件。

NICE GFX Studio 及 AI 设计服务是另行授权的收费产品。运行库使用权与设计器订阅相互独立；订阅结束后，已导出的应用仍可继续运行和商业分发。其中复制的运行库、字体、图标和其他第三方材料继续遵守各自许可。

核心绘图库无需安装 TFT_eSPI 或 Adafruit_GFX。部分历史示例仍含有 Bodmer 或 Adafruit 的作品，相关文件及来源见[绘图与示例归属说明](THIRD_PARTY_NOTICES.md#scope-of-the-graphics-attribution-record)。随库提供的第三方代码和素材沿用各自的许可，详见[第三方声明](THIRD_PARTY_NOTICES.md)、[字体许可](src/Fonts/licenses)和[图标许可](src/Graphics/LICENSE-Font-Awesome.txt)。部分示例及图片的授权范围尚待核实。

## 可选：内联彩色 emoji

独立扩展 **nice_gfx_emoji** 支持 Arduino 和原生 ESP-IDF。包含 `<NICE_GFX_Emoji.h>`，在启动时调用一次 `nice_gfx::emoji::enable()`，屏幕及 Sprite 的 `drawString`、`print` 和 `textWidth` 即可混排普通 UTF-8 文字与 😀 ❤️ ⭐ 🔥 ✅ ☀️。每枚占当前字体行高宽，中文覆盖仍由所选字体决定；不组合旗帜、肤色或 ZWJ 字簇。主库默认不链接 emoji 图像。详见同级扩展的 [README、许可及示例](../nice_gfx_emoji/README.md)。
