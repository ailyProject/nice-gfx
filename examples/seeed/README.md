# Seeed 开发板示例

在 Arduino IDE 的 NICE_GFX 示例菜单中打开 `seeed`，按板卡和屏幕选择草图。

## Wio Terminal

安装 **Seeed SAMD Boards**，在开发板菜单选择 **Seeeduino Wio Terminal**。先运行 [WioTerminal_Hello](WioTerminal_Hello/WioTerminal_Hello.ino)。上传后，板载屏中央应显示 “Hello, Wio Terminal!”。草图直接创建 `nice_gfx::WioTerminalDisplay`，调用 `begin()` 即可初始化板载 ILI9341、设置横屏（旋转 3，320×240）并点亮背光。无需外接屏幕或填写 SPI 引脚。

Wio Terminal 使用五向键和顶部按键输入，没有板载触摸屏。

- [WioFieldLab](WioFieldLab/README.md) 演示按键导航、板载传感器、SD 记录、红外和 Wi-Fi。编译前按该示例的说明安装依赖。
- [WioTerminal_Validation](WioTerminal_Validation/README.md) 从板载屏读回像素，验证绘图、Sprite 和传输。串口波特率为 115200。
- 在 Wio 上运行通用 [Graphics_Benchmark](../10_Performance/Graphics_Benchmark/README.md) 时，可将草图的 `BenchmarkApp.h` 中的 `kRotation` 设为 3，以横屏运行。

在库仓库根目录也可以用 Arduino CLI 编译入门示例。

```sh
arduino-cli compile --fqbn Seeeduino:samd:seeed_wio_terminal --library . examples/seeed/WioTerminal_Hello
```

## EE04 电子纸驱动板

[SeeedEpaper](SeeedEpaper/SeeedEpaper.ino) 演示 EE04 搭配 7.5 英寸 UC8179 黑白屏。板级配置负责 GPIO 与供电，屏幕类型选择面板驱动。草图绘制边框和文字，再在 `loop()` 中调用 `pollDisplay(millis())` 推进刷新。使用其他驱动板或屏幕时，请分别核对板型和面板版本。

## XIAO ESP32S3 屏幕扩展板

[GfxTouchDemo](GfxTouchDemo/README.md) 使用 XIAO ESP32S3 和 Round Display，演示圆屏上的触摸、滑块与页面切换。

使用 ESP32 Arduino core，选择与手中模块匹配的 XIAO 板型。点屏可以沿用 WioTerminal_Hello 的绘图代码，将 `display` 的声明换成对应的类型，例如 `nice_gfx::XiaoRoundDisplay display;`。

| 主板 | 屏幕 | 显示类型（位于 `nice_gfx` 命名空间） |
| --- | --- | --- |
| XIAO ESP32S3 | Round Display，240×240 | `XiaoRoundDisplay` |
| XIAO ESP32S3 Plus | 0.96 英寸 IPS，80×160 | `SeeedXiaoEsp32S3Plus096Display` |
| XIAO ESP32S3 Plus | 1.14 英寸 IPS，135×240 | `SeeedXiaoEsp32S3Plus114Display` |
| XIAO ESP32S3 Plus | 1.47 英寸 IPS，172×320 | `SeeedXiaoEsp32S3Plus147Display` |
