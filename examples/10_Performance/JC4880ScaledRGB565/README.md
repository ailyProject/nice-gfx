# JC4880 低分辨率 RGB565 示例

打开 [JC4880ScaledRGB565.ino](JC4880ScaledRGB565.ino) 可运行一个独立的渲染循环。应用填充 400 × 240 RGB565 画面，`Jc4880ScaledPresentation` 用 ESP32-P4 的 PPA 缩放、旋转，交给 JC4880P443C_I_W 的 800 × 480 横屏输出。四角应依次显示左上红、右上绿、左下蓝、右下黄，白条沿水平方向移动。

## 设备与编译

安装 NICE_GFX，然后在 Arduino IDE 选择 ESP32P4 Dev Module。JC4880P443C_I_W 的 pre-v3 设备使用 `ChipVariant=prev3`，启用 PSRAM，选择 16 MiB Flash 和 `app3M_fat9M_16MB` 分区。若使用其他芯片修订，按实物选择对应的 Chip Variant。此接口面向 ESP-IDF 5.5.5、6.1.1 和 ESP32-P4 的 MIPI DSI、PPA、PSRAM；不支持的目标会让 `NICE_GFX_JC4880_SCALED_PRESENTATION_AVAILABLE` 为 0。

使用 Arduino CLI 时，在 NICE_GFX 库根目录运行下列命令。

```sh
arduino-cli compile --fqbn "esp32:esp32:esp32p4:USBMode=hwcdc,CDCOnBoot=cdc,ChipVariant=prev3,FlashSize=16M,PSRAM=enabled,PartitionScheme=app3M_fat9M_16MB" --library "." "examples/10_Performance/JC4880ScaledRGB565"
```

示例已用 Arduino-ESP32 3.3.12 的上述配置编译通过。

## 接入自己的画面

包含 `<NICE_GFX.h>` 和 `<Display/Presets/Jc4880ScaledPresentation.h>`，声明 `nice_gfx::Jc4880ScaledPresentation<400, 240>`，并在 `setup()` 中调用 `begin()`。应用从 `acquire()` 取得一块可写的原生 `uint16_t` RGB565 画布，每行 400 个像素。画完调用 `submit()`，之后由呈现器管理该缓冲区，应用下一帧须重新取得画布。如要放弃未提交的绘制，可以调用 `cancel()`。

若 `acquire()` 暂时返回空指针，应用可以做其他工作，或在默认后台模式中调用 `waitForScene()` 等待有限的 FreeRTOS tick，并在返回后重新获取。检查 `status()` 可区分正在等待缓冲区和驱动错误。默认开启后台呈现和三块扫描缓冲。若模板第三项改为 `false`，由应用在循环中持续调用 `poll()` 推进呈现，`waitForScene()` 不会在该模式中等待。

同一块屏幕只使用一个显示宿主。应用在同一任务中依次取得、绘制和提交帧，并像示例一样打开板卡背光。触摸、音频、游戏逻辑和渲染仍由应用提供。画面须为 5:3，且从场景宽度到 800 像素的 PPA 缩放比例须能用 1/16 表示。帧调度由应用决定，示例每秒最多提交约 60 帧。
