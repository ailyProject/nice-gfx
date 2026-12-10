# ChipIntelli CI130X 示例

安装 ChipIntelli CI130X Arduino 开发板包和 NICE_GFX，在 Arduino IDE 选择手中的板型，从 **NICE_GFX → chipintelli** 打开与屏幕匹配的草图。

| 示例 | 硬件与用途 |
| --- | --- |
| [CI130X_SSD1306](CI130X_SSD1306/README.md) | 128×64 I²C OLED，每秒显示运行时间。按板型核对固定的 SDA、SCL 和模块地址。 |
| [CI130X_ST7789](CI130X_ST7789/README.md) | easyVoice CI1306 与 240×240 SPI 彩屏，显示色条、方向标记和局部刷新动画。 |

两例均使用内置字体。引脚表和串口输出见各草图说明，软件 SPI 的频率限制见 [CI13XX 平台说明](../../src/Platform/CI13XX/README.md)。
