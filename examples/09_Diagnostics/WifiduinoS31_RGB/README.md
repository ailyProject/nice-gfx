# Wifiduino S31 · EP28062S

用于 Wifiduino S31、V1.2 底板与 2.8 寸 RGB 转接板。屏幕原生方向为竖屏 480 × 640，控制器为 ST7701。资料标注触控为 GT911，实机在 0x5D 的产品 ID 寄存器返回了 `963`。示例支持这两种产品标识。

在 Arduino IDE 选择 **ESP32S31 Dev Module**，Flash 选 16 MB，USB CDC On Boot 选 Disabled。通过板上的 **UART** 接口观察 115200 波特率的日志。示例使用 Arduino-ESP32 4.0.0-RC1 构建。

```cpp
#include <NICE_GFX.h>

nice_gfx::WifiduinoS31Display lcd;

void setup() {
  if (lcd.begin()) lcd.fillScreen(GFX_RED);
}
void loop() {}
```

| 信号 | ESP32-S31 GPIO |
| --- | --- |
| PCLK / HSYNC / VSYNC / DE | 40 / 35 / 38 / 44 |
| 3 线命令 CS / SCL / SDA | 25 / 8 / 34 |
| LCD 与 GT911 共用复位，低有效 | 33 |
| 背光，高有效 | 42 |
| 触摸 SDA / SCL | 6 / 7 |

面板使用厂商 `EP28062S_287.c` 的 FW 初始化序列。RGB565 使用面板每组数据线的低 5、6、5 位。每行 572 个时钟，每帧 672 行。水平同步脉宽、后肩、前肩为 2、44、46，垂直分别为 2、14、16。

默认只初始化显示。诊断画面上半部从左至右显示带 R、G、B 标记的红、绿、蓝色条，中部灰阶从黑过渡到白，外沿为一像素白框。串口每 3 秒打印 RGB 外设的 VSYNC 帧数与周期。接入触摸排线后，可发送 `t` 开始探测，查看触点并绘制黄色轨迹。

## 绘制性能

普通构造 `WifiduinoS31Display lcd;` 使用约 60 Hz。本诊断固件上电使用本板实测的最高档。项目如需相同设置，可以直接构造 `nice_gfx::WifiduinoS31Display lcd(nullptr, nullptr, nice_gfx::WifiduinoS31Display::FastPixelClockHz);`。运行中通过 `lcd.setPixelClockHz(hz)` 切换时，SDK 在帧边界应用新时钟。控制器资料以 60 Hz 为典型值，RGB 接口规定 DOTCLK 周期最短 33 ns。配套的 EP28062S 模组资料未给出玻璃的最高保证刷新率。[ST7701 数据手册，第 49、75 页](https://www.focuslcds.com/wp-content/uploads/Drivers/ST7701.pdf#page=49)

| 串口按键 | 请求的像素时钟 | 竖屏实测 FPS | 90° 横屏实测 FPS |
| --- | ---: | ---: | ---: |
| `6` | 23.06304 MHz | 60.15 | 60.15 |
| `7` | 28.8288 MHz | 74.93 | 74.93 |
| `8` | 30 MHz | 78.05 | 78.05 |

发送 `f` 测当前档位，每个方向上传 900 帧，`F` 延长到每个方向 3,600 帧。每帧上传 307,200 个 RGB565 像素，包含变化的帧号和移动的白色标记。FPS 由 RGB DMA 换帧中断的时间戳计算。`submitted` 和 `switches` 分别记录提交和已确认的换帧，`repeated` 根据相邻换帧时间与独立的 VSYNC 周期估计额外扫描次数。`pixels` 核对每个方向最后一帧的全部像素。此项测试使用有逐帧 DMA 时间戳的三缓冲模式。各档位的 900 帧测试均无重复扫描或超时。

最终固件复位后以 30 MHz 启动，竖屏和横屏各长测 3,600 帧，各用时 46.126 秒，均确认了 3,600 次 DMA 换帧。最长间隔分别为 12.820 ms 和 12.821 ms，重复扫描估计值与超时次数均为零。两个方向末帧的全部 307,200 个像素均通过核对。

ESP32-S31 的同步 `pushImage()` 会为反复使用的整屏固件常量图保留两份原始 RGB565 数据。缓存仅用于支持帧缓冲贴图的后端、紧密排列的完整图像和运行固件的只读数据段。某张图首次出现时直接上传，再次出现时按需复制到 PSRAM。每个显示对象最多保留两张 480 × 640 的图，共 1,228,800 字节。没有可用空间即使用原图。可变 RAM 图和应用自行映射的 Flash 地址不会按地址复用。实测交替上传两个常量图视图并叠加每帧变化的标记，缓存预热后在 30 MHz 下两个方向均为 78.05 FPS。只使用一次的 Flash 素材仍受读取带宽限制。

### 16 MHz 基线

使用 `WifiduinoS31Display` 的项目重新编译后，普通填充、贴图和批量绘制会自动使用 RGB 帧缓冲的局部更新优化。同一画面的多次绘制可放进一对 `lcd.startWrite()` 和 `lcd.endWrite()`，以便一次提交。预设默认启用 PPA 和原子换帧。在本次测试的 SDK 上优先分配三个帧缓冲，显存不足时回退到两个。

串口发送 `r` 可复测。每种操作预热 4 帧，再连续采样 32 帧。下表是本板在 480 × 640、16 MHz PCLK、三缓冲下的一次实测。绘制耗时包含获取可写缓冲区，未计入提交时等待 VSYNC 的时间。

| 每帧操作 | 优化前绘制时间 | 优化后绘制时间 | 优化后平均从上一帧复制的像素 |
| --- | ---: | ---: | ---: |
| 整屏交替填色 | 9.835 ms | 3.026 ms | 0 |
| 原位置填充 32 × 32 色块 | 6.953 ms | 0.122 ms | 0 |
| 原位置绘制 32 × 32 RGB565 图片 | 7.008 ms | 0.266 ms | 0 |
| 同帧填充色块、绘图和画点 | 7.218 ms | 0.712 ms | 1,025 |

优化前这四项每帧都会从上一帧复制 307,200 像素。包含提交等待的平均帧间隔约为 24.02 ms，对应约 41.6 Hz。移动图块和交错更新区域时，实际复制量取决于两个缓冲区之间的差异。基准结束后，`VERIFY retention=PASS` 表示对局部绘制、直接映射写入与取消一帧后的最终画面进行了全屏逐像素核对，随后恢复色条。

同一块板强制使用双缓冲时也通过了这项核对。双缓冲可能在开始绘制时等待 VSYNC，因此其 `draw_us` 包含等待另一块缓冲区可写的时间。

## 640 × 480 横屏整屏贴图

保持 LCD 原生扫描时序，用 `AdaptiveVideoDisplay<480, 640>` 选择横屏。在 100% 软件亮度下，常规 `pushImage()` 上传一张覆盖全屏的不透明 RGB565 图片时，PPA 可以直接把图片旋转写入下一帧。紧密排列且按 RGB565 像素对齐的 PSRAM 图片、未加密 Flash 中的内存映射图片都可以直接读取。带行间距的源图、按字节错位的源图和加密 Flash 图片会先复制到旋转后端已有的缓冲区。

```cpp
#include <NICE_GFX.h>
#include <Display/AdaptiveVideoDisplay.h>

nice_gfx::WifiduinoS31Display lcd;
using Screen = nice_gfx::AdaptiveVideoDisplay<480, 640>;
auto &physical = *nice_gfx::frameBackend(lcd);
Screen::Portrait rotated(physical);
Screen gfx(physical, rotated);

void setup() {
  if (!lcd.begin() || gfx.selectOrientation(1) != nice_gfx::Status::Ok) return;
  gfx.setSwapBytes(true);  // 输入为本机字节序的 uint16_t RGB565 数组
}

void showFrame(const uint16_t *image) {
  gfx.pushImage(0, 0, 640, 480, image);
  gfx.present();
}

void loop() {}  // 应用有新画面时调用 showFrame(image)
```

串口发送 `l` 可对比原生和 90° 两个方向。测试交替上传两张不同的图，每次修改第一个像素，每组预热 4 帧后取 32 帧平均值。`isolated_us` 是上一次换帧完成后单次贴图并提交所用的时间，`stream_us` 是连续贴图时的平均提交间隔。测试对两种 RGB565 字节序逐像素核对画面，并检查同一批次中裁剪贴图和叠加像素只提交一帧。结束后恢复竖屏色条。

此前在 16 MHz PCLK、三缓冲、对齐 PSRAM 源图下，测得竖屏单次上传为 6.94 ms，90° 横屏为 6.76 ms，两种字节序结果一致。连续提交的平均间隔均为 24.02 ms。更早的横屏条带转置路径上传同尺寸图片需 32.68 ms。

在相同的 16 MHz 基线测试中，直接从 Flash 上传 64 字节对齐的常量数组约需 24.6 ms，连续提交约 40.7 帧/秒。源图保存在 PSRAM 时，两种方向均可达到该档位的 41.6 Hz。

## 屏幕与触摸诊断

黑屏时，发送 `a` 通过 3 线命令要求面板强制全白（ALLPON），发送 `w` 用 RGB 帧缓冲绘制全白，发送 `p` 恢复正常模式和色条。`b` 将背光短暂关闭再常开。`BL request` 与 `MCU pin` 可用于核对 GPIO42 的输出电平。启动时会读取 ST7701 的电源、方向和像素格式寄存器；切换全白与正常模式时会读取图像模式寄存器（RDDIM）。如果返回值始终为 FF，或随 MCU 内部上下拉变化，无法用它证明 LCD 收到了命令。

按配套转接板原理图，FPC3 的 2 脚 LED+ 接 5 V，1 脚 LED− 经 R9（33 Ω）接 Q2。背光常开时，可直接测量转接板上 C1 的电源端对地电压，再测 R9 两端压差；背光电流约为该压差除以 33 Ω。

底板将 LCD 与 GT911 的复位引脚相连。示例先初始化显示，再在 0x5D、0x14 探测 GT911，使用轮询读取触摸。若自行创建 `TouchWire`，保持其 reset 和 irq 参数为 -1。GPIO20–25 与底板的 SD 信号复用，显示开启时应将这些引脚留给 RGB 数据及 LCD 片选。
