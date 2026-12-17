# ST7701 / GT911 / TCA9554 接线示例

在 Arduino IDE 中选择 ESP32-S3、16 MB Flash 和 OPI PSRAM。使用 Arduino-ESP32 4.0.0 或更高版本，配套的 ESP-IDF 至少为 6.1.1。复制示例时保留整个 `Waveshare4B` 目录。

- [Hardware.h](Hardware.h) 定义板级接线、上电复位时序和 RGB 配置。
- [TCA9554.h](TCA9554.h) 是本示例自带的 GPIO 扩展器驱动。它通过 [I2cWire](../../../src/Platform/Arduino/I2cWire.h) 访问扩展器，用三个扩展引脚发送 ST7701 的 9 位命令。
- [ST7701_RGB.h](../../../src/Drivers/Display/Video/ST7701_RGB.h) 提供 Type1 面板初始化序列。[GT911.h](../../../src/Drivers/Touch/GT911.h) 提供触摸驱动。

I²C 的 SDA 和 SCL 分别接 GPIO47 和 GPIO48。TCA9554 地址为 `0x20`，P0、P1、P2 分别用作命令片选、数据和时钟。P7 复位 LCD，P5 复位 GT911，复位时将 P6 拉低以选择 GT911 地址 `0x5D`。背光由 GPIO4 控制，低电平点亮。

`Hardware.h` 通过 `RgbConfig::commandWrite` 和 `commandContext` 把本地发送函数交给 RGB 显示驱动。面板初始化命令通过 TCA9554 发送，像素数据通过并行 RGB 接口传输。

帧缓冲使用 RGB565，Type1 面板的 COLMOD 为 `0x60`，采用 RGB666 DPI 引脚模式。示例将 RGB 像素时钟设为 12 MHz，RGB 扫描中断在核心 0 上运行。

### 迁移使用板卡预设的旧草图

原来包含 `<Drivers/IO/TCA9554.h>` 的草图可复制本例的 [TCA9554.h](TCA9554.h)，改用 `#include "TCA9554.h"` 和 `waveshare4b::Tca9554CommandBus`。原来无参构造 `WaveshareTouchLcd4B` 的草图，可复用本例的 [Hardware.h](Hardware.h)，把 I²C 总线、命令回调和上下文传给预设。调用 `gfx.begin()` 前先准备板载外设：

```cpp
#include <NICE_GFX.h>
#include "Hardware.h"

nice_gfx::WaveshareTouchLcd4B gfx(boardI2cBus(),
    waveshare4b::Tca9554CommandBus::write, &displayCommandBus());

void setup() {
  if (!beginBoardPeripherals() || !gfx.begin()) return;
}

void loop() {}
```
