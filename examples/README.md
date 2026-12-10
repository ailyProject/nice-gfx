# Arduino 示例程序

编号目录按功能组织，编号表示建议学习顺序。绑定具体开发板、品牌模块或芯片的示例放在对应的小写目录。草图主文件与所在文件夹同名，可从 Arduino IDE 的 NICE_GFX 示例菜单打开。

单色屏可从[反白菜单](07_UI/MonochromeMenu/README.md)开始。电子纸的初始化、局刷与非阻塞更新见[刷新诊断](09_Diagnostics/EpaperRefresh/README.md)。预设与平台限制见[显示设备与平台](../README_ZH.md#显示设备与平台)。

| 目录 | 内容 | 建议从这里开始 |
| --- | --- | --- |
| `01_Basics` | 初始化、字体选择、第一行文字 | [Hello_Display](01_Basics/Hello_Display/Hello_Display.ino) |
| `02_Graphics` | 图元、渐变、抗锯齿、裁剪与视口 | [Basic_Shapes](02_Graphics/Basic_Shapes/Basic_Shapes.ino) |
| `03_Text` | 字体、UTF-8、对齐、数值与文本 Sprite | [Monospace_Fonts](03_Text/Monospace_Fonts/Monospace_Fonts.ino) |
| `04_Images` | 位图、JPEG、PNG、Flash 与文件系统 | [GFX_Flash_Bitmap](04_Images/GFX_Flash_Bitmap/GFX_Flash_Bitmap.ino) |
| `05_Sprites` | 离屏绘制、色深、滚动、旋转与透明合成 | [Sprite_Basics](05_Sprites/Sprite_Basics/Sprite_Basics.ino) |
| `06_Touch` | 触摸接线、校准、采样和按钮交互 | [Touch_calibrate](06_Touch/Touch_calibrate/Touch_calibrate.ino) |
| `07_UI` | 菜单、组件与动画 | [AnimationGallery](07_UI/AnimationGallery/README.md) |
| `08_Applications` | 时钟、仪表、图表与游戏 | [GFX_Clock](08_Applications/GFX_Clock/GFX_Clock.ino) |
| `09_Diagnostics` | 显示信息、色序、读写与触摸诊断 | [Display_Color_Bars](09_Diagnostics/Display_Color_Bars/Display_Color_Bars.ino) |
| `10_Performance` | 绘图、DMA、传输与 UI 性能测试 | [Graphics_Benchmark](10_Performance/Graphics_Benchmark/README.md) |

按硬件查找示例：

| 目录 | 硬件与用途 |
| --- | --- |
| [chipintelli](chipintelli/README.md) | CI130X 驱动 SSD1306 I²C 单色屏或 ST7789 软件 SPI 彩屏 |
| [ch13613](CATALOG.md#ch13613) | ESP32-S3 驱动 CH13613 QSPI 屏，测试 DMA 传输 |
| [espressif](CATALOG.md#espressif) | ESP8266、ESP32 系列芯片及乐鑫开发板，包括 Mosaico、S31-Korvo，以及 P4X-C5 的 MIPI 缩放显示和局部更新 |
| [openjumper](CATALOG.md#openjumper) | OJoy ESP32-S3 的动态图像与触摸，Wifiduino S31 搭配 EP28062S 的 RGB 显示诊断 |
| [seeed](seeed/README.md) | Wio Terminal、XIAO 圆屏触摸和 EE04 电子纸 |
| [waveshare](CATALOG.md#waveshare) | 4B 板载屏初始化和 1.9 英寸模块电容触摸 |

[查看全部示例](CATALOG.md)。

## 运行通用示例

1. 安装 NICE_GFX 和所用开发板的 Arduino core。
2. 打开 Hello_Display，对照下方的示例接线核对显示类型、引脚、旋转与背光。接线不同时，按「硬件配置」修改草图内的 `Hardware.h`。
3. 在 IDE 中选择实际开发板，编译并上传；串口使用 115200 baud。
4. 依次运行 Basic_Shapes、Display_Color_Bars 和 Sprite_Basics，检查图形、色序和离屏绘制。

在库仓库根目录可用 Arduino CLI 编译此示例。

```powershell
arduino-cli compile --fqbn esp32:esp32:esp32s3 --library . examples/01_Basics/Hello_Display
```

这些入门示例使用 `ExampleDisplay gfx;`，布局从旋转后的 `gfx.width()`、`gfx.height()` 计算。Hello_Display 建议至少 64×64；Sprite_Basics 需要至少 64×32，使用不超过 96×32 的 RGB565 Sprite，像素缓冲最多约 6 KiB，另有对象与分配开销。

Hello_Display、Basic_Shapes 和 Display_Color_Bars 的 `ExampleDrawing.h` 将图形画入两行 RGB565 Sprite 后提交，像素缓冲约为 `屏幕宽度 × 4` 字节；无需全屏缓冲，也能输出到要求 2×2 窗口对齐的 CH13613。绘图回调会按条带重复执行，状态更新应放在回调外。

## 硬件配置

通用草图的 `Hardware.h` 引用库内的 [ExampleBoard.h](../src/Display/Presets/ExampleBoard.h)，共用默认接线。若要单独调整一个示例，将这个共享头文件的内容复制到该草图的 `Hardware.h`，再修改对应平台下的显示类型、构造引脚或触摸配置。

共享配置为外接屏提供以下示例接线。

| 目标 | 显示器 | 示例连接 |
| --- | --- | --- |
| ESP32-S3 | CH13613 QSPI | CS 45、reset 7、clock 17、D0…D3 为 8/16/15/18 |
| 经典 ESP32 | ILI9341 SPI | CS 5、DC 2、reset 4、clock 18、MOSI 23、MISO 19 |
| 其他 ESP32 目标 | ILI9341 SPI | CS 7、DC 2、reset 3、clock 4、MOSI 6、MISO 5 |
| ESP8266 | ILI9341 SPI | CS 15、DC 0、reset 2、clock 14、MOSI 13、MISO 12 |
| RP2040 | ILI9341 SPI | CS 17、DC 20、reset 21、clock 18、MOSI 19、MISO 16 |
| 其他 Arduino core | ILI9341 SPI | CS 10、DC 9、reset 8，使用 variant SPI 引脚 |

通用入口通过 `exampleRotation()` 读取旋转方向，通过 `exampleBacklightPin()` 读取背光引脚。部分草图在 `setup()` 中自行设置旋转。

外接 XPT2046 的触摸示例通过 `exampleAttachTouch(gfx)` 初始化控制器。ESP32-S3 示例的 clock、MOSI、MISO、CS 分别连接 GPIO 10、11、12、13。其他触摸芯片参见[电容触摸示例](waveshare/Vendor_Capacitive_Touch/Vendor_Capacitive_Touch.ino)和[触摸驱动目录](../src/Drivers/Touch)。

## 示例布局与依赖

同一功能的不同布局使用 `Compact`、`Wide` 等后缀区分，并与同功能示例放在一起。部分草图使用固定坐标；运行前检查草图注释、旋转、坐标范围和缓冲内存。图库中的复杂眼睛动画也有专用接线。

主库仅提供 `GfxMonoLatin16`，使用 `gfx.setFont(nice_gfx::fonts::GfxMonoLatin16)` 选择。含 `NICE_Font_*.h` 的示例还需安装 `nice_gfx_fonts`；每个头文件只引入对应字体。Sprite 单独选字。详见[字体示例说明](03_Text/README.md)与[字体指南](../src/Fonts/README.md)。

JPEG/PNG 解码、SD/文件系统、Wi-Fi 和传感器等依赖按各草图安装。面板或外设专用示例列出各自的硬件要求，见 [CH13613 QSPI](ch13613/CH13613_QSPI_Demo/CH13613_QSPI_Demo.ino) 和 [MosaicoCameraDemo](espressif/MosaicoCameraDemo/README.md)。

[Waveshare4B](waveshare/Waveshare4B/README.md) 复用库的 ST7701 显示驱动、GT911 触摸驱动和通用命令回调。草图负责 TCA9554 扩展引脚、面板命令传输及显示屏与触摸的复位顺序。

GfxTouchDemo 附可导入的编辑器项目、生成的 `ui.h` 和业务回调。安装示例列出的库后，可直接在 Arduino IDE 中打开草图编译。修改设计后应使用与运行库 ABI 匹配的 Studio 编译器重新导出。

## 维护

通用示例复用库内默认配置。新增草图若依赖某款板的固定接线、上电时序或板载外设，放入对应品牌目录；演示特定芯片接口时，可按芯片或芯片厂商归档。复制单个草图时请保留该文件夹内的辅助头文件与资源。迁移后同步更新[示例索引](CATALOG.md)、编译命令和 IDE 菜单路径。
