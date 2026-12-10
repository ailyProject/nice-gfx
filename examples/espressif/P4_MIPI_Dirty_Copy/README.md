# ESP32P4X MIPI 局部 RGB565 上传测试

在乐鑫 ESP32-P4X-C5-Function-EV-Board 的 1024×600 配套屏上，比较从 PSRAM 上传矩形区域时的耗时与像素结果。两组都使用板型预设的面板时序和单个扫描缓冲。`auto` 使用预设的复制加速设置，`cpu` 关闭 PPA、GDMA 和 DMA2D 复制。小矩形、带行间填充的数据、未对齐的源地址、不同字节序和整行更新都使用同一组输入进行对照。

## 运行

按[官方板屏幕诊断](../P4XC5_Display/README.md)连接 7 英寸 EK79007 模块及电源。在 Arduino IDE 选择 **ESP32P4 Dev Module**、**v3.00 or newer**（ESP32P4X）、16 MB Flash，启用 PSRAM。从 NICE_GFX → espressif 打开 [P4_MIPI_Dirty_Copy](P4_MIPI_Dirty_Copy.ino)。在库根目录也可运行以下命令。

```sh
arduino-cli compile --fqbn "esp32:esp32:esp32p4:ChipVariant=postv3,FlashSize=16M,PSRAM=enabled,PartitionScheme=app3M_fat9M_16MB,USBMode=hwcdc,CDCOnBoot=cdc" --library . examples/espressif/P4_MIPI_Dirty_Copy
```

上传后打开 115200 波特率串口，看到 `READY` 后发送 `r`。程序执行十对测试，每对交替安排两种配置的先后顺序。比较计时时可把第 0 对作为预热。程序在扫描帧事件后约 1.6 ms 开始计时，`us` 为 `beginFrame()` 到 `commitFrame()` 返回的耗时。

`bad=0` 表示目标区域及周边保护像素校验通过。`cpu`、`ppa`、`gdma` 和 `dma2d` 是本次上传由各路径处理的像素数；具体数值取决于当前 SDK、硬件和输入布局。`routed=1` 表示这些计数与矩形面积一致，CPU 基线还会检查所有像素均走 CPU 路径。全部用例通过后串口输出 `PASS MIPI dirty copy`。
