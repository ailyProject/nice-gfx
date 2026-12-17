# ESP32P4X MIPI 屏上的 RGB565 缩放

本例在乐鑫 ESP32-P4X-C5-Function-EV-Board 上绘制 512×300 的 RGB565 画布，使用 PPA 将画面放大两倍，输出到配套的 1024×600 EK79007 横屏。四角应依次为左上红、右上绿、左下蓝、右下黄，中间的白条向右移动。

## 编译与运行

按[官方板配套屏接线说明](../P4XC5_Display/README.md)连接排线、复位、背光和供电。使用 Arduino-ESP32 4.0.0 和 ESP-IDF 6.1.1，在 IDE 选择 **ESP32P4 Dev Module**、**v3.00 or newer**（ESP32P4X）、16 MB Flash，并启用 PSRAM。从 NICE_GFX → espressif 打开 [P4_MIPI_Scaled_RGB565](P4_MIPI_Scaled_RGB565.ino)，或在库根目录运行以下命令。

```sh
arduino-cli compile --fqbn "esp32:esp32:esp32p4:ChipVariant=postv3,FlashSize=16M,PSRAM=enabled,PartitionScheme=app3M_fat9M_16MB,USBMode=hwcdc,CDCOnBoot=cdc" --library . examples/espressif/P4_MIPI_Scaled_RGB565
```

## 替换绘图内容

在 `drawScene()` 中写入自己的 RGB565 像素，每行 `SceneWidth` 个像素。`acquire()` 返回可写画布，`submit()` 把画布交给后台缩放和显示。若暂时没有可写画布，草图会短暂等待并重试。示例按约 16.7 ms 的间隔提交，这是应用设定的节奏。

`Board` 提供面板尺寸、时序和背光引脚，`P4MipiScaledPresentation` 负责缩放和切换扫描缓冲。移植到配备其他 MIPI 屏的 P4 板时，替换板型和画布尺寸，并核对缩放比例与显示方向。
