# ESP32-P4X-C5-Function-EV-Board 屏幕诊断

配套液晶模组为 AML070JGI50-07403L，使用 EK79007 + EK73217，原生横屏 1024×600。此预设使用乐鑫 C5 版开发板的 RGB565、双通道 MIPI DSI（每通道 1000 Mbps）和 48 MHz 像素时钟。水平同步、后肩、前肩分别为 10、120、120，垂直分别为 1、20、20，按这些参数计算的扫描频率为 58.78 Hz。[模组规格书](https://dl.espressif.com/dl/schematics/display_datasheet.pdf#page=3) · [乐鑫板级参数](https://github.com/espressif/esp-board-manager/blob/main/esp_boards/esp32_p4x_c5_function_ev/board_devices.yaml)

## 接线与运行

1. 断电后，将反向线序排线从主板的 **MIPI DSI** 接到屏幕转接板。主板 J1 的 GPIO27、GPIO26 分别接转接板 J6 的 **RST_LCD**、**PWM**。给转接板接 USB 供电，或按官方手册接 5V 和 GND。触摸通过排线上的 I²C 连接，SDA 为 GPIO7，SCL 为 GPIO8。[乐鑫开发板接线图](https://docs.espressif.com/projects/esp-dev-kits/zh_CN/latest/esp32p4/esp32-p4x-c5-function-ev-board/user_guide.html)
2. 在 Arduino IDE 中打开 `NICE_GFX → espressif → P4XC5_Display`。当前库要求 **Arduino-ESP32 4.0.0** 和 **ESP-IDF 6.1.1** 或更高版本。选择 **ESP32P4 Dev Module**、**v3.00 or newer**（ESP32P4X，实测修订 v3.2）、PSRAM Enabled、16 MB Flash、80 MHz。通过主板 **USB Serial/JTAG** 上传时选择 Hardware CDC and JTAG，启用 USB CDC On Boot。
3. 打开 115200 波特率串口。启动时输出屏幕初始化状态、PSRAM 容量及 GT911 探测结果。观察色带从左到右依次为红、绿、蓝、青、品红、黄、白、黑。点击屏幕时会在触点绘制圆圈，并输出坐标。发送 `r` 可重测。

若串口显示 `GT911 init_status=0`，同时出现 `link_timeouts=1`、扫描为 0 或屏幕全黑，先确认 LCD 转接板的 5 V 电源。触摸芯片可从排线取得 3.3 V，而液晶偏压和背光需要转接板的 5 V。断电核对 RST_LCD、PWM 及排线后，给转接板供电，再复位主板让面板重新执行初始化。[屏幕转接板原理图](https://dl.espressif.com/dl/schematics/esp32-p4-function-ev-board-lcd-subboard-schematics.pdf)

在自己的草图中，可声明 `nice_gfx::Esp32P4XC5FunctionEvBoardDisplay gfx;`，调用 `gfx.begin()` 初始化显示和背光。需要 GT911 触摸时，再调用 `gfx.beginTouch()`。

## 读数

- `init_us` 为 `beginChecked()` 的耗时，包含面板复位、唤醒和显示后端初始化。
- `FILL` 分别测量 1024×600 整屏和 64×64 局部更新。每项先预热 4 次，再取 60 次均值。`draw_us` 计到填充调用返回，`draw_and_present_us` 还计入结束绘制及等待。
- `INHERIT` 统计每次更新为保留上一帧画面而复制的像素和耗时。`FRAMEBUFFER retention=PASS` 表示从帧缓冲读回的色块及相邻像素正确。
- `SCAN` 由 DPI 的 VSYNC 回调测量，表示扫描引擎刷新频率。屏幕的实际色序、背光和触摸位置可用色带与圆圈核对。
- 该预设在 SDK 支持独立的帧缓冲释放和垂直同步回调时使用双缓冲，否则使用单缓冲。每块 RGB565 缓冲为 1,228,800 字节。同一帧的多个图元可以用 `gfx.startWrite()` 和 `gfx.endWrite()` 包起来，在一帧画完后提交。

## ESP32P4X v3.2 配套实屏验证

在同一块开发板和原配屏上对照，使用 Arduino-ESP32 3.3.12、32 MB PSRAM、相同的双缓冲和时序，两次均开启 SDK 默认的命令和逐帧应答。旧版使用手工填写相同时序的 EK79007 预设。新版通过帧缓冲像素读回，实屏八色带及 GT911 触点位置均已确认。

| 测量项 | 调优前 | 调优后 |
| --- | ---: | ---: |
| 显示初始化 | 450.1 ms | 330.1 ms |
| 64×64 更新时从上一帧复制的像素 | 614,400 | 4,096 |
| 64×64 绘制调用平均耗时 | 11.30 ms | 0.25 ms |
| 整屏绘制调用平均耗时 | 14.36 ms | 14.34 ms |
| 含帧提交的平均耗时 | 17.01 ms | 17.01 ms |

VSYNC 的周期约 17.01 ms，折合 58.78 Hz。局部更新主要减少 CPU 等待内存复制的时间，提交节拍由屏幕时序决定。
