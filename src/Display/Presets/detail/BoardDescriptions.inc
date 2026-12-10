// Presentation data is linked only by callers of the catalog or a board's preset().
// Name, id, label, display class, FQBN, display profile, generic, pin labels, touch controller, notes.
NICE_GFX_BOARD_DESCRIPTION(AiVox, "ai-vox","aivox","AiVoxDisplay","esp32:esp32:esp32s3","UNKNOWN_0x0_UNKNOWN", false,
    "{\"cs\":\"-1\",\"dc\":\"-1\",\"reset\":\"-1\",\"sck\":\"-1\",\"mosi\":\"-1\",\"miso\":\"-1\",\"backlight\":\"-1\",\"dataPins\":[],\"touchIrq\":\"-1\",\"touchSda\":\"-1\",\"touchScl\":\"-1\",\"touchReset\":\"-1\"}",
    "none", "源配置未声明屏幕分辨率，请核对硬件后复制到手动配置。\n源配置未明确显示控制器，需确认型号与驱动。")
NICE_GFX_BOARD_DESCRIPTION(CubicCoreCar, "cubic-core-car","Cubic","CubicCoreCarDisplay","esp32:esp32:esp32","SSD1306_128x64_I2C", false,
    "{\"cs\":\"-1\",\"dc\":\"-1\",\"reset\":\"-1\",\"sck\":\"-1\",\"mosi\":\"-1\",\"miso\":\"-1\",\"backlight\":\"-1\",\"dataPins\":[],\"touchIrq\":\"-1\",\"touchSda\":\"-1\",\"touchScl\":\"-1\",\"touchReset\":\"-1\",\"displaySda\":\"21\",\"displayScl\":\"22\"}",
    "none", "当前显示目录尚未适配 SSD1306 128×64 I2C。")
NICE_GFX_BOARD_DESCRIPTION(CustomSpi, "custom-spi","自定义开发板与接线","CustomSpiDisplay","esp32:esp32:esp32s3","ILI9341_240x320_SPI", true,
    "{\"cs\":\"10\",\"dc\":\"9\",\"reset\":\"8\",\"sck\":\"12\",\"mosi\":\"11\",\"miso\":\"13\",\"backlight\":\"-1\",\"dataPins\":[\"8\",\"16\",\"15\",\"18\",\"4\",\"5\",\"6\",\"7\",\"19\",\"20\",\"21\",\"22\",\"23\",\"24\",\"25\",\"26\"],\"touchIrq\":\"-1\",\"touchSda\":\"4\",\"touchScl\":\"5\",\"touchReset\":\"-1\"}",
    "none", "")
NICE_GFX_BOARD_DESCRIPTION(UnihikerK10, "df-unihiker-k10","Unihiker K10","UnihikerK10Display","UNIHIKER:esp32:k10","ILI9341_240x320_SPI", false,
    "{\"cs\":\"14\",\"dc\":\"13\",\"reset\":\"-1\",\"sck\":\"12\",\"mosi\":\"21\",\"miso\":\"-1\",\"backlight\":\"-1\",\"dataPins\":[],\"touchIrq\":\"-1\",\"touchSda\":\"-1\",\"touchScl\":\"-1\",\"touchReset\":\"-1\"}",
    "none", "背光由 TCA9555 扩展芯片控制，需补充 UNIHIKER K10 板级初始化。")
NICE_GFX_BOARD_DESCRIPTION(EspMosaico, "esp-mosaico","ESP-Mosaico V1.2","EspMosaicoDisplay","esp32:esp32:esp_mosaico:USBMode=default,CDCOnBoot=cdc,PartitionScheme=app3M_fat9M_16MB","CO5300_480x480_QSPI", false,
    "{\"cs\":\"50\",\"dc\":\"-1\",\"reset\":\"44\",\"sck\":\"42\",\"mosi\":\"-1\",\"miso\":\"-1\",\"backlight\":\"-1\",\"dataPins\":[\"36\",\"51\",\"35\",\"9\"],\"touchIrq\":\"6\",\"touchSda\":\"56\",\"touchScl\":\"3\",\"touchReset\":\"-1\"}",
    "cst9220", "")
NICE_GFX_BOARD_DESCRIPTION(Esp32S31Korvo1, "esp32-s31-korvo-1","ESP32-S31-Korvo-1","Esp32S31Korvo1Display","esp32:esp32:esp32s31:FlashSize=16M,PartitionScheme=app3M_fat9M_16MB,CDCOnBoot=default","ST7262_800x480_RGB", false,
    "{\"cs\":\"-1\",\"dc\":\"-1\",\"reset\":\"-1\",\"sck\":\"-1\",\"mosi\":\"-1\",\"miso\":\"-1\",\"backlight\":\"-1\",\"dataPins\":[\"8\",\"9\",\"10\",\"11\",\"12\",\"13\",\"14\",\"15\",\"16\",\"17\",\"18\",\"19\",\"33\",\"34\",\"35\",\"36\"],\"touchIrq\":\"-1\",\"touchSda\":\"0\",\"touchScl\":\"1\",\"touchReset\":\"-1\"}",
    "gt1151", "")
NICE_GFX_BOARD_DESCRIPTION(Esp32, "esp32","ESP32 通用接线","Esp32Display","esp32:esp32:esp32","ILI9341_240x320_SPI", true,
    "{\"cs\":\"5\",\"dc\":\"2\",\"reset\":\"4\",\"sck\":\"18\",\"mosi\":\"23\",\"miso\":\"19\",\"backlight\":\"-1\",\"dataPins\":[\"8\",\"16\",\"15\",\"18\",\"4\",\"5\",\"6\",\"7\",\"19\",\"20\",\"21\",\"22\",\"23\",\"24\",\"25\",\"26\"],\"touchIrq\":\"-1\",\"touchSda\":\"4\",\"touchScl\":\"5\",\"touchReset\":\"-1\"}",
    "none", "")
NICE_GFX_BOARD_DESCRIPTION(Esp32S3Ili9341, "esp32s3-ili9341","ESP32-S3 通用接线","Esp32S3Ili9341Display","esp32:esp32:esp32s3","ILI9341_240x320_SPI", true,
    "{\"cs\":\"10\",\"dc\":\"9\",\"reset\":\"8\",\"sck\":\"12\",\"mosi\":\"11\",\"miso\":\"13\",\"backlight\":\"-1\",\"dataPins\":[\"8\",\"16\",\"15\",\"18\",\"4\",\"5\",\"6\",\"7\",\"19\",\"20\",\"21\",\"22\",\"23\",\"24\",\"25\",\"26\"],\"touchIrq\":\"-1\",\"touchSda\":\"4\",\"touchScl\":\"5\",\"touchReset\":\"-1\"}",
    "none", "")
NICE_GFX_BOARD_DESCRIPTION(HeltecWiFiLoRa32V3, "heltec-wifi-lora-32-v3","Heltec WiFi LoRa 32 V3","HeltecWiFiLoRa32V3Display","esp32:esp32:heltec_wifi_lora_32_V3","SSD1306_128x64_I2C", false,
    "{\"cs\":\"-1\",\"dc\":\"-1\",\"reset\":\"21\",\"sck\":\"-1\",\"mosi\":\"-1\",\"miso\":\"-1\",\"backlight\":\"-1\",\"dataPins\":[],\"touchIrq\":\"-1\",\"touchSda\":\"-1\",\"touchScl\":\"-1\",\"touchReset\":\"-1\",\"displaySda\":\"17\",\"displayScl\":\"18\"}",
    "none", "当前显示目录尚未适配 SSD1306 128×64 I2C。")
NICE_GFX_BOARD_DESCRIPTION(Jc1060P470CIWY, "jc1060p470c-i-w-y","JC1060P470C_I_W_Y (V3)","Jc1060P470CIWYDisplay","esp32:esp32:esp32p4:ChipVariant=postv3,FlashSize=16M,PSRAM=enabled,PartitionScheme=app3M_fat9M_16MB","JD9165_1024x600_MIPI", false,
    "{\"cs\":\"-1\",\"dc\":\"-1\",\"reset\":\"5\",\"sck\":\"-1\",\"mosi\":\"-1\",\"miso\":\"-1\",\"backlight\":\"23\",\"dataPins\":[\"-1\",\"-1\",\"-1\",\"-1\",\"-1\",\"-1\",\"-1\",\"-1\",\"-1\",\"-1\",\"-1\",\"-1\",\"-1\",\"-1\",\"-1\",\"-1\"],\"touchIrq\":\"-1\",\"touchSda\":\"7\",\"touchScl\":\"8\",\"touchReset\":\"-1\"}",
    "gt911", "适用于资料包P4V3X_V3 New_Panel；ESP32P4X 选择 ChipVariant=postv3。\n按V3 Arduino示例使用LCD复位GPIO5、GPIO23高有效背光、GT911地址0x5D及SDA7/SCL8；触摸RESET/INT保留-1轮询。\n资料包旧V1.0原理图/BSP标注LCD复位GPIO0，与V3新屏示例不同；本预设以V3新屏代码为准，不作为旧版预设。\n包含完整JD9165新屏初始化；音频、ESP32-C6无线、SD、以太网、相机与RS485由应用另行接入；尚未真机验证。")
NICE_GFX_BOARD_DESCRIPTION(Jc4880P443CIW, "jc4880p443c-i-w","JC4880P443C_I_W","Jc4880P443CIWDisplay","esp32:esp32:esp32p4:ChipVariant=prev3,FlashSize=16M,PSRAM=enabled,PartitionScheme=app3M_fat9M_16MB","ST7701_480x800_MIPI", false,
    "{\"cs\":\"-1\",\"dc\":\"-1\",\"reset\":\"5\",\"sck\":\"-1\",\"mosi\":\"-1\",\"miso\":\"-1\",\"backlight\":\"23\",\"dataPins\":[\"-1\",\"-1\",\"-1\",\"-1\",\"-1\",\"-1\",\"-1\",\"-1\",\"-1\",\"-1\",\"-1\",\"-1\",\"-1\",\"-1\",\"-1\",\"-1\"],\"touchIrq\":\"21\",\"touchSda\":\"7\",\"touchScl\":\"8\",\"touchReset\":\"22\"}",
    "gt911", "默认构建对应显示基准使用的 ESP32P4-OLD rev 1.3。相同接线的 ESP32P4X 使用 ChipVariant=postv3。\n按资料包使用专用 ST7701 初始化序列，屏幕复位 GPIO5，背光 GPIO23 高有效。GT911 地址 0x5D，SDA7/SCL8 与音频和相机控制共用，原理图触摸 RESET22/INT21。\n原生竖屏 480×800、旋转 0。ESP32-C6 无线、音频、相机、SD 与 RS485 由应用另行接入。")
NICE_GFX_BOARD_DESCRIPTION(LilygoTDisplayS3, "lilygo-t-display-s3","LilyGO T-Display-S3","LilygoTDisplayS3Display","esp32:esp32:lilygo_t_display_s3","ST7789_170x320_PARALLEL8", false,
    "{\"cs\":\"6\",\"dc\":\"7\",\"reset\":\"5\",\"sck\":\"-1\",\"mosi\":\"-1\",\"miso\":\"-1\",\"backlight\":\"38\",\"dataPins\":[\"39\",\"40\",\"41\",\"42\",\"45\",\"46\",\"47\",\"48\"],\"touchIrq\":\"-1\",\"touchSda\":\"-1\",\"touchScl\":\"-1\",\"touchReset\":\"-1\",\"displayPower\":\"15\"}",
    "none", "当前显示目录尚未适配 ST7789 170×320 PARALLEL8。")
NICE_GFX_BOARD_DESCRIPTION(Linkbit213Tricolor, "linkbit-213-tricolor","Linkbit 2.13 英寸三色墨水屏","Linkbit213TricolorDisplay","esp32:esp32:esp32c3:CDCOnBoot=cdc","NGFX_GXEPD2_213_Z98C", false,
    "{\"cs\":\"2\",\"dc\":\"3\",\"reset\":\"1\",\"sck\":\"6\",\"mosi\":\"7\",\"miso\":\"-1\",\"backlight\":\"-1\",\"dataPins\":[],\"touchIrq\":\"-1\",\"touchSda\":\"-1\",\"touchScl\":\"-1\",\"touchReset\":\"-1\",\"busy\":\"0\"}",
    "none", "GDEY0213Z98 三色屏暂无 NICE_GFX 原生协议。旧版 Studio 导出使用 GxEPD2 适配器。")
NICE_GFX_BOARD_DESCRIPTION(Linkbit, "linkbit","linkbit","LinkbitDisplay","esp32:esp32:esp32c3","EPD-CZ04_104x212_SPI", false,
    "{\"cs\":\"2\",\"dc\":\"3\",\"reset\":\"1\",\"sck\":\"6\",\"mosi\":\"7\",\"miso\":\"-1\",\"backlight\":\"-1\",\"dataPins\":[],\"touchIrq\":\"-1\",\"touchSda\":\"-1\",\"touchScl\":\"-1\",\"touchReset\":\"-1\",\"displayBusy\":\"0\"}",
    "none", "当前显示目录尚未适配 EPD-CZ04 104×212 SPI。")
NICE_GFX_BOARD_DESCRIPTION(M5AtomS3, "m5stack-atoms3","M5AtomS3","M5AtomS3Display","esp32:esp32:m5stack_atoms3","GC9107_128x128_SPI", false,
    "{\"cs\":\"15\",\"dc\":\"33\",\"reset\":\"34\",\"sck\":\"17\",\"mosi\":\"21\",\"miso\":\"-1\",\"backlight\":\"16\",\"dataPins\":[],\"touchIrq\":\"-1\",\"touchSda\":\"-1\",\"touchScl\":\"-1\",\"touchReset\":\"-1\"}",
    "none", "存在 GC9107 / ST7735S 屏幕版本，需确认实物版本。")
NICE_GFX_BOARD_DESCRIPTION(M5Cardputer, "m5stack-cardputer","M5Cardputer","M5CardputerDisplay","esp32:esp32:m5stack_cardputer","ST7789_135x240_SPI", false,
    "{\"cs\":\"37\",\"dc\":\"34\",\"reset\":\"33\",\"sck\":\"36\",\"mosi\":\"35\",\"miso\":\"-1\",\"backlight\":\"38\",\"dataPins\":[],\"touchIrq\":\"-1\",\"touchSda\":\"-1\",\"touchScl\":\"-1\",\"touchReset\":\"-1\"}",
    "none", "当前显示目录尚未适配 ST7789 240×135 SPI。\n板载键盘或旋转编码器尚未接入输入适配。\n需核对屏幕偏移与反色初始化。")
NICE_GFX_BOARD_DESCRIPTION(M5Core, "m5stack-core","M5Core","M5CoreDisplay","esp32:esp32:m5stack_core","ILI9342C_320x240_SPI", false,
    "{\"cs\":\"14\",\"dc\":\"27\",\"reset\":\"33\",\"sck\":\"18\",\"mosi\":\"23\",\"miso\":\"19\",\"backlight\":\"32\",\"dataPins\":[],\"touchIrq\":\"-1\",\"touchSda\":\"-1\",\"touchScl\":\"-1\",\"touchReset\":\"-1\"}",
    "none", "当前显示目录尚未适配 ILI9342C 320×240 SPI。")
NICE_GFX_BOARD_DESCRIPTION(M5Core2, "m5stack-core2","M5Core2","M5Core2Display","esp32:esp32:m5stack_core2","ILI9342C_320x240_SPI", false,
    "{\"cs\":\"5\",\"dc\":\"15\",\"reset\":\"-1\",\"sck\":\"18\",\"mosi\":\"23\",\"miso\":\"38\",\"backlight\":\"-1\",\"dataPins\":[],\"touchIrq\":\"-1\",\"touchSda\":\"-1\",\"touchScl\":\"-1\",\"touchReset\":\"-1\"}",
    "none", "当前显示目录尚未适配 ILI9342C 320×240 SPI。\n需适配板载电源、背光或复位控制，请参阅 source 中的官方配置。\n板载 FT6336U 触摸驱动尚未接入。\n存在 ILI9342C / ILI9342E 屏幕版本，需确认实物版本。")
NICE_GFX_BOARD_DESCRIPTION(M5CoreInk, "m5stack-coreink","M5CoreInk","M5CoreInkDisplay","esp32:esp32:m5stack_coreink","GDEW0154M09_200x200_SPI", false,
    "{\"cs\":\"9\",\"dc\":\"15\",\"reset\":\"0\",\"sck\":\"18\",\"mosi\":\"23\",\"miso\":\"34\",\"backlight\":\"-1\",\"dataPins\":[],\"touchIrq\":\"-1\",\"touchSda\":\"-1\",\"touchScl\":\"-1\",\"touchReset\":\"-1\",\"displayBusy\":\"4\"}",
    "none", "当前显示目录尚未适配 GDEW0154M09 200×200 SPI。\n需适配板载电源、背光或复位控制，请参阅 source 中的官方配置。\n存在 GDEW0154M09 / GDEW0154D67 屏幕版本，需确认实物版本。")
NICE_GFX_BOARD_DESCRIPTION(M5CoreS3, "m5stack-cores3","M5CoreS3","M5CoreS3Display","esp32:esp32:m5stack_cores3","ILI9342C_320x240_SPI", false,
    "{\"cs\":\"3\",\"dc\":\"35\",\"reset\":\"-1\",\"sck\":\"36\",\"mosi\":\"37\",\"miso\":\"35\",\"backlight\":\"-1\",\"dataPins\":[],\"touchIrq\":\"-1\",\"touchSda\":\"-1\",\"touchScl\":\"-1\",\"touchReset\":\"-1\"}",
    "none", "当前显示目录尚未适配 ILI9342C 320×240 SPI。\n需适配板载电源、背光或复位控制，请参阅 source 中的官方配置。\n板载 FT6336 触摸驱动尚未接入。\n存在 ILI9342C / ILI9342E 屏幕版本，需确认实物版本。")
NICE_GFX_BOARD_DESCRIPTION(M5Dial, "m5stack-dial","M5Dial","M5DialDisplay","esp32:esp32:m5stack_dial","GC9A01_240x240_SPI", false,
    "{\"cs\":\"7\",\"dc\":\"4\",\"reset\":\"8\",\"sck\":\"6\",\"mosi\":\"5\",\"miso\":\"-1\",\"backlight\":\"9\",\"dataPins\":[],\"touchIrq\":\"-1\",\"touchSda\":\"-1\",\"touchScl\":\"-1\",\"touchReset\":\"-1\"}",
    "none", "需适配板载电源、背光或复位控制，请参阅 source 中的官方配置。\n板载 FT3267 触摸驱动尚未接入。\n板载键盘或旋转编码器尚未接入输入适配。\n需核对屏幕偏移与反色初始化。")
NICE_GFX_BOARD_DESCRIPTION(M5DinMeter, "m5stack-dinmeter","M5DinMeter","M5DinMeterDisplay","esp32:esp32:m5stack_dinmeter","ST7789V2_135x240_SPI", false,
    "{\"cs\":\"7\",\"dc\":\"4\",\"reset\":\"8\",\"sck\":\"6\",\"mosi\":\"5\",\"miso\":\"-1\",\"backlight\":\"9\",\"dataPins\":[],\"touchIrq\":\"-1\",\"touchSda\":\"-1\",\"touchScl\":\"-1\",\"touchReset\":\"-1\"}",
    "none", "当前显示目录尚未适配 ST7789V2 135×240 SPI。\n需适配板载电源、背光或复位控制，请参阅 source 中的官方配置。\n板载键盘或旋转编码器尚未接入输入适配。\n需核对屏幕偏移与反色初始化。")
NICE_GFX_BOARD_DESCRIPTION(M5Fire, "m5stack-fire","M5Fire","M5FireDisplay","esp32:esp32:m5stack_fire","ILI9342C_320x240_SPI", false,
    "{\"cs\":\"14\",\"dc\":\"27\",\"reset\":\"33\",\"sck\":\"18\",\"mosi\":\"23\",\"miso\":\"19\",\"backlight\":\"32\",\"dataPins\":[],\"touchIrq\":\"-1\",\"touchSda\":\"-1\",\"touchScl\":\"-1\",\"touchReset\":\"-1\"}",
    "none", "当前显示目录尚未适配 ILI9342C 320×240 SPI。")
NICE_GFX_BOARD_DESCRIPTION(M5Paper, "m5stack-paper","M5Paper","M5PaperDisplay","esp32:esp32:m5stack_paper","IT8951_960x540_SPI", false,
    "{\"cs\":\"15\",\"dc\":\"-1\",\"reset\":\"23\",\"sck\":\"14\",\"mosi\":\"12\",\"miso\":\"13\",\"backlight\":\"-1\",\"dataPins\":[],\"touchIrq\":\"-1\",\"touchSda\":\"-1\",\"touchScl\":\"-1\",\"touchReset\":\"-1\",\"displayBusy\":\"27\"}",
    "none", "当前显示目录尚未适配 IT8951 960×540 SPI。\n需适配板载电源、背光或复位控制，请参阅 source 中的官方配置。\n板载 GT911 触摸驱动尚未接入。")
NICE_GFX_BOARD_DESCRIPTION(M5Station, "m5stack-station","M5Station","M5StationDisplay","esp32:esp32:m5stack_station","ST7789_135x240_SPI", false,
    "{\"cs\":\"5\",\"dc\":\"19\",\"reset\":\"15\",\"sck\":\"18\",\"mosi\":\"23\",\"miso\":\"-1\",\"backlight\":\"-1\",\"dataPins\":[],\"touchIrq\":\"-1\",\"touchSda\":\"-1\",\"touchScl\":\"-1\",\"touchReset\":\"-1\"}",
    "none", "当前显示目录尚未适配 ST7789 240×135 SPI。\n需适配板载电源、背光或复位控制，请参阅 source 中的官方配置。\n需核对屏幕偏移与反色初始化。")
NICE_GFX_BOARD_DESCRIPTION(M5StickCPlus, "m5stack-stickc-plus","M5StickCPlus","M5StickCPlusDisplay","esp32:esp32:m5stack_stickc_plus","ST7789_135x240_SPI", false,
    "{\"cs\":\"5\",\"dc\":\"23\",\"reset\":\"18\",\"sck\":\"13\",\"mosi\":\"15\",\"miso\":\"14\",\"backlight\":\"-1\",\"dataPins\":[],\"touchIrq\":\"-1\",\"touchSda\":\"-1\",\"touchScl\":\"-1\",\"touchReset\":\"-1\"}",
    "none", "当前显示目录尚未适配 ST7789 135×240 SPI。\n需适配板载电源、背光或复位控制，请参阅 source 中的官方配置。\n需核对屏幕偏移与反色初始化。")
NICE_GFX_BOARD_DESCRIPTION(M5StickCPlus2, "m5stack-stickc-plus2","M5StickCPlus2","M5StickCPlus2Display","esp32:esp32:m5stack_stickc_plus2","ST7789_135x240_SPI", false,
    "{\"cs\":\"5\",\"dc\":\"14\",\"reset\":\"12\",\"sck\":\"13\",\"mosi\":\"15\",\"miso\":\"-1\",\"backlight\":\"27\",\"dataPins\":[],\"touchIrq\":\"-1\",\"touchSda\":\"-1\",\"touchScl\":\"-1\",\"touchReset\":\"-1\"}",
    "none", "当前显示目录尚未适配 ST7789 135×240 SPI。\n需适配板载电源、背光或复位控制，请参阅 source 中的官方配置。\n需核对屏幕偏移与反色初始化。")
NICE_GFX_BOARD_DESCRIPTION(M5StickC, "m5stack-stickc","M5StickC","M5StickCDisplay","esp32:esp32:m5stack_stickc","ST7735S_80x160_SPI", false,
    "{\"cs\":\"5\",\"dc\":\"23\",\"reset\":\"18\",\"sck\":\"13\",\"mosi\":\"15\",\"miso\":\"14\",\"backlight\":\"-1\",\"dataPins\":[],\"touchIrq\":\"-1\",\"touchSda\":\"-1\",\"touchScl\":\"-1\",\"touchReset\":\"-1\"}",
    "none", "当前显示目录尚未适配 ST7735S 80×160 SPI。\n需适配板载电源、背光或复位控制，请参阅 source 中的官方配置。\n需核对屏幕偏移与反色初始化。")
NICE_GFX_BOARD_DESCRIPTION(M5Tab5, "m5stack-tab5","M5Tab5","M5Tab5Display","esp32:esp32:m5stack_tab5","ILI9881C_720x1280_MIPI", false,
    "{\"cs\":\"-1\",\"dc\":\"-1\",\"reset\":\"-1\",\"sck\":\"-1\",\"mosi\":\"-1\",\"miso\":\"-1\",\"backlight\":\"22\",\"dataPins\":[],\"touchIrq\":\"-1\",\"touchSda\":\"-1\",\"touchScl\":\"-1\",\"touchReset\":\"-1\"}",
    "none", "当前显示目录尚未适配 ILI9881C 720×1280 MIPI。\n需适配板载电源、背光或复位控制，请参阅 source 中的官方配置。\n板载 GT911 or ST7123 触摸驱动尚未接入。\n存在 ILI9881C / ST7121 / ST7123 屏幕版本，需确认实物版本。")
NICE_GFX_BOARD_DESCRIPTION(M5Tough, "m5stack-tough","M5Tough","M5ToughDisplay","esp32:esp32:m5stack_tough","ILI9342C_320x240_SPI", false,
    "{\"cs\":\"5\",\"dc\":\"15\",\"reset\":\"-1\",\"sck\":\"18\",\"mosi\":\"23\",\"miso\":\"38\",\"backlight\":\"-1\",\"dataPins\":[],\"touchIrq\":\"-1\",\"touchSda\":\"-1\",\"touchScl\":\"-1\",\"touchReset\":\"-1\"}",
    "none", "当前显示目录尚未适配 ILI9342C 320×240 SPI。\n需适配板载电源、背光或复位控制，请参阅 source 中的官方配置。\n板载 CHSC6540 触摸驱动尚未接入。")
NICE_GFX_BOARD_DESCRIPTION(MPython2, "mpython-2","掌控板2.0","MPython2Display","esp32:esp32:esp32","UNKNOWN_128x64_I2C", false,
    "{\"cs\":\"-1\",\"dc\":\"-1\",\"reset\":\"-1\",\"sck\":\"-1\",\"mosi\":\"-1\",\"miso\":\"-1\",\"backlight\":\"-1\",\"dataPins\":[],\"touchIrq\":\"-1\",\"touchSda\":\"-1\",\"touchScl\":\"-1\",\"touchReset\":\"-1\",\"displaySda\":\"23\",\"displayScl\":\"22\"}",
    "none", "源配置未明确显示控制器，需确认型号与驱动。")
NICE_GFX_BOARD_DESCRIPTION(MPython3, "mpython-3","掌控板3.0","MPython3Display","esp32:esp32:esp32s3","ST7789_172x320_SPI", false,
    "{\"cs\":\"34\",\"dc\":\"35\",\"reset\":\"-1\",\"sck\":\"36\",\"mosi\":\"37\",\"miso\":\"-1\",\"backlight\":\"33\",\"dataPins\":[],\"touchIrq\":\"-1\",\"touchSda\":\"-1\",\"touchScl\":\"-1\",\"touchReset\":\"-1\"}",
    "none", "当前显示目录尚无 ST7789 172×320 配置；需适配显存偏移与复位初始化。")
NICE_GFX_BOARD_DESCRIPTION(OjBadge, "oj-badge","OJBadge","OjBadgeDisplay","esp32:esp32:esp32s3","GC9A01_240x240_SPI", false,
    "{\"cs\":\"13\",\"dc\":\"14\",\"reset\":\"11\",\"sck\":\"12\",\"mosi\":\"10\",\"miso\":\"-1\",\"backlight\":\"16\",\"dataPins\":[],\"touchIrq\":\"-1\",\"touchSda\":\"-1\",\"touchScl\":\"-1\",\"touchReset\":\"-1\",\"displaySda\":\"6\",\"displayScl\":\"7\"}",
    "none", "CST816S 触摸与 LCD_CTRL17 板级初始化尚未接入。")
NICE_GFX_BOARD_DESCRIPTION(OjEasyVoiceLab, "oj-easyvoicelab-1306","EasyVoiceLab 1306","OjEasyVoiceLabDisplay","chipintelli:ci13xx:easyvoice_1306_dev","UNKNOWN_0x0_I2C", false,
    "{\"cs\":\"-1\",\"dc\":\"-1\",\"reset\":\"-1\",\"sck\":\"-1\",\"mosi\":\"-1\",\"miso\":\"-1\",\"backlight\":\"-1\",\"dataPins\":[],\"touchIrq\":\"-1\",\"touchSda\":\"-1\",\"touchScl\":\"-1\",\"touchReset\":\"-1\",\"displaySda\":\"11\",\"displayScl\":\"12\"}",
    "none", "源配置未声明屏幕分辨率，请核对硬件后复制到手动配置。\n源配置未明确显示控制器，需确认型号与驱动。")
NICE_GFX_BOARD_DESCRIPTION(OjAiotKitLcd, "oj-esp32-aiot-kit-lcd","ESP32S3AIOT · LCD","OjAiotKitLcdDisplay","esp32:esp32:esp32s3","ST7789_240x240_SPI", false,
    "{\"cs\":\"44\",\"dc\":\"43\",\"reset\":\"-1\",\"sck\":\"21\",\"mosi\":\"47\",\"miso\":\"-1\",\"backlight\":\"-1\",\"dataPins\":[],\"touchIrq\":\"-1\",\"touchSda\":\"-1\",\"touchScl\":\"-1\",\"touchReset\":\"-1\"}",
    "none", "")
NICE_GFX_BOARD_DESCRIPTION(OjAiotKitOled, "oj-esp32-aiot-kit-oled","ESP32S3AIOT · OLED","OjAiotKitOledDisplay","esp32:esp32:esp32s3","UNKNOWN_0x0_I2C", false,
    "{\"cs\":\"-1\",\"dc\":\"-1\",\"reset\":\"-1\",\"sck\":\"-1\",\"mosi\":\"-1\",\"miso\":\"-1\",\"backlight\":\"-1\",\"dataPins\":[],\"touchIrq\":\"-1\",\"touchSda\":\"-1\",\"touchScl\":\"-1\",\"touchReset\":\"-1\"}",
    "none", "源配置未声明屏幕分辨率，请核对硬件后复制到手动配置。\n源配置未明确显示控制器，需确认型号与驱动。")
NICE_GFX_BOARD_DESCRIPTION(OjEsp32S3Basic, "oj-esp32s3basic","ESP32 AIOT Basic","OjEsp32S3BasicDisplay","esp32:esp32:esp32s3","ST7789_240x240_SPI", false,
    "{\"cs\":\"44\",\"dc\":\"43\",\"reset\":\"-1\",\"sck\":\"21\",\"mosi\":\"47\",\"miso\":\"-1\",\"backlight\":\"-1\",\"dataPins\":[],\"touchIrq\":\"-1\",\"touchSda\":\"-1\",\"touchScl\":\"-1\",\"touchReset\":\"-1\"}",
    "none", "")
NICE_GFX_BOARD_DESCRIPTION(OjOjoy, "oj-ojoy","OJoy ESP32-S3 + CH13613 480×480","OjOjoyDisplay","esp32:esp32:esp32s3:FlashMode=qio,FlashSize=16M,PartitionScheme=custom,PSRAM=opi,USBMode=hwcdc,CDCOnBoot=cdc","CH13613_480x480_QSPI", false,
    "{\"cs\":\"45\",\"dc\":\"-1\",\"reset\":\"7\",\"sck\":\"17\",\"mosi\":\"8\",\"miso\":\"-1\",\"backlight\":\"-1\",\"dataPins\":[\"8\",\"16\",\"15\",\"18\"],\"touchIrq\":\"10\",\"touchSda\":\"21\",\"touchScl\":\"47\",\"touchReset\":\"48\"}",
    "chsc6417", "")
NICE_GFX_BOARD_DESCRIPTION(Rp2040, "rp2040","Raspberry Pi Pico","Rp2040Display","rp2040:rp2040:rpipico","ILI9341_240x320_SPI", true,
    "{\"cs\":\"17\",\"dc\":\"20\",\"reset\":\"21\",\"sck\":\"18\",\"mosi\":\"19\",\"miso\":\"16\",\"backlight\":\"-1\",\"dataPins\":[\"8\",\"16\",\"15\",\"18\",\"4\",\"5\",\"6\",\"7\",\"19\",\"20\",\"21\",\"22\",\"23\",\"24\",\"25\",\"26\"],\"touchIrq\":\"-1\",\"touchSda\":\"4\",\"touchScl\":\"5\",\"touchReset\":\"-1\"}",
    "none", "")
NICE_GFX_BOARD_DESCRIPTION(SeeedGroveBeginnerKit, "sd-grove-beginner-kit","Grove Beginner Kit","SeeedGroveBeginnerKitDisplay","arduino:avr:uno","SSD1306_128x64_I2C", false,
    "{\"cs\":\"-1\",\"dc\":\"-1\",\"reset\":\"-1\",\"sck\":\"-1\",\"mosi\":\"-1\",\"miso\":\"-1\",\"backlight\":\"-1\",\"dataPins\":[],\"touchIrq\":\"-1\",\"touchSda\":\"-1\",\"touchScl\":\"-1\",\"touchReset\":\"-1\",\"displaySda\":\"A4\",\"displayScl\":\"A5\"}",
    "none", "当前显示目录尚未适配 SSD1306 128×64 I2C。\n当前编译型 UI 不支持 AVR 目标。")
NICE_GFX_BOARD_DESCRIPTION(SeeedEe02Spectra133, "seeed-ee02-spectra133","Seeed EE02 + 13.3″ Spectra 6","SeeedEe02Spectra133Display","esp32:esp32:esp32s3:PSRAM=opi,FlashSize=32M","NGFX_SEEED_1330_SPECTRA6", false,
    "{\"cs\":\"44\",\"dc\":\"10\",\"reset\":\"38\",\"sck\":\"7\",\"mosi\":\"9\",\"miso\":\"-1\",\"backlight\":\"-1\",\"dataPins\":[\"8\",\"16\",\"15\",\"18\",\"4\",\"5\",\"6\",\"7\",\"19\",\"20\",\"21\",\"22\",\"23\",\"24\",\"25\",\"26\"],\"touchIrq\":\"-1\",\"touchSda\":\"4\",\"touchScl\":\"5\",\"touchReset\":\"-1\",\"busy\":\"4\",\"extraCs0\":\"41\"}",
    "none", "")
NICE_GFX_BOARD_DESCRIPTION(SeeedEe03103, "seeed-ee03-103","Seeed EE03 + 10.3″ 灰阶屏","SeeedEe03103Display","esp32:esp32:esp32s3:PSRAM=opi,FlashSize=32M","NGFX_SEEED_1030_GRAY16", false,
    "{\"cs\":\"44\",\"dc\":\"-1\",\"reset\":\"38\",\"sck\":\"7\",\"mosi\":\"9\",\"miso\":\"8\",\"backlight\":\"-1\",\"dataPins\":[\"8\",\"16\",\"15\",\"18\",\"4\",\"5\",\"6\",\"7\",\"19\",\"20\",\"21\",\"22\",\"23\",\"24\",\"25\",\"26\"],\"touchIrq\":\"-1\",\"touchSda\":\"4\",\"touchScl\":\"5\",\"touchReset\":\"-1\",\"busy\":\"4\",\"extraCs0\":\"-1\"}",
    "none", "")
NICE_GFX_BOARD_DESCRIPTION(SeeedEe0475, "seeed-ee04-75","Seeed EE04 + 7.5″ 黑白屏","SeeedEe0475Display","esp32:esp32:esp32s3:PSRAM=opi,FlashSize=32M","NGFX_SEEED_750_BW", false,
    "{\"cs\":\"44\",\"dc\":\"10\",\"reset\":\"38\",\"sck\":\"7\",\"mosi\":\"9\",\"miso\":\"-1\",\"backlight\":\"-1\",\"dataPins\":[\"8\",\"16\",\"15\",\"18\",\"4\",\"5\",\"6\",\"7\",\"19\",\"20\",\"21\",\"22\",\"23\",\"24\",\"25\",\"26\"],\"touchIrq\":\"-1\",\"touchSda\":\"4\",\"touchScl\":\"5\",\"touchReset\":\"-1\",\"busy\":\"4\",\"extraCs0\":\"-1\"}",
    "none", "")
NICE_GFX_BOARD_DESCRIPTION(SeeedEe0575, "seeed-ee05-75","Seeed EE05 + 7.5″ 黑白屏","SeeedEe0575Display","esp32:esp32:esp32s3:PSRAM=opi,FlashSize=32M","NGFX_SEEED_750_BW", false,
    "{\"cs\":\"44\",\"dc\":\"10\",\"reset\":\"38\",\"sck\":\"7\",\"mosi\":\"9\",\"miso\":\"-1\",\"backlight\":\"-1\",\"dataPins\":[\"8\",\"16\",\"15\",\"18\",\"4\",\"5\",\"6\",\"7\",\"19\",\"20\",\"21\",\"22\",\"23\",\"24\",\"25\",\"26\"],\"touchIrq\":\"-1\",\"touchSda\":\"4\",\"touchScl\":\"5\",\"touchReset\":\"-1\",\"busy\":\"4\",\"extraCs0\":\"-1\"}",
    "none", "")
NICE_GFX_BOARD_DESCRIPTION(SeeedReterminalE1001, "seeed-reterminal-e1001","Seeed reTerminal E1001","SeeedReterminalE1001Display","esp32:esp32:esp32s3:PSRAM=opi,FlashSize=32M","NGFX_SEEED_RETERMINAL_E1001", false,
    "{\"cs\":\"10\",\"dc\":\"11\",\"reset\":\"12\",\"sck\":\"7\",\"mosi\":\"9\",\"miso\":\"8\",\"backlight\":\"-1\",\"dataPins\":[\"8\",\"16\",\"15\",\"18\",\"4\",\"5\",\"6\",\"7\",\"19\",\"20\",\"21\",\"22\",\"23\",\"24\",\"25\",\"26\"],\"touchIrq\":\"-1\",\"touchSda\":\"4\",\"touchScl\":\"5\",\"touchReset\":\"-1\",\"busy\":\"13\",\"extraCs0\":\"-1\"}",
    "none", "")
NICE_GFX_BOARD_DESCRIPTION(SeeedReterminalE1002, "seeed-reterminal-e1002","Seeed reTerminal E1002","SeeedReterminalE1002Display","esp32:esp32:esp32s3:PSRAM=opi,FlashSize=32M","NGFX_SEEED_RETERMINAL_E1002", false,
    "{\"cs\":\"10\",\"dc\":\"11\",\"reset\":\"12\",\"sck\":\"7\",\"mosi\":\"9\",\"miso\":\"8\",\"backlight\":\"-1\",\"dataPins\":[\"8\",\"16\",\"15\",\"18\",\"4\",\"5\",\"6\",\"7\",\"19\",\"20\",\"21\",\"22\",\"23\",\"24\",\"25\",\"26\"],\"touchIrq\":\"-1\",\"touchSda\":\"4\",\"touchScl\":\"5\",\"touchReset\":\"-1\",\"busy\":\"13\",\"extraCs0\":\"-1\"}",
    "none", "")
NICE_GFX_BOARD_DESCRIPTION(SeeedReterminalE1003, "seeed-reterminal-e1003","Seeed reTerminal E1003","SeeedReterminalE1003Display","esp32:esp32:esp32s3:PSRAM=opi,FlashSize=32M","NGFX_SEEED_RETERMINAL_E1003", false,
    "{\"cs\":\"10\",\"dc\":\"-1\",\"reset\":\"12\",\"sck\":\"7\",\"mosi\":\"9\",\"miso\":\"8\",\"backlight\":\"-1\",\"dataPins\":[\"8\",\"16\",\"15\",\"18\",\"4\",\"5\",\"6\",\"7\",\"19\",\"20\",\"21\",\"22\",\"23\",\"24\",\"25\",\"26\"],\"touchIrq\":\"-1\",\"touchSda\":\"4\",\"touchScl\":\"5\",\"touchReset\":\"-1\",\"busy\":\"13\",\"extraCs0\":\"-1\"}",
    "none", "硬件具有电容触摸；当前 NICE_GFX 导出使用实体按键，未接入该机型触摸协议。")
NICE_GFX_BOARD_DESCRIPTION(SeeedReterminalE1004, "seeed-reterminal-e1004","Seeed reTerminal E1004","SeeedReterminalE1004Display","esp32:esp32:esp32s3:PSRAM=opi,FlashSize=32M","NGFX_SEEED_RETERMINAL_E1004", false,
    "{\"cs\":\"10\",\"dc\":\"11\",\"reset\":\"38\",\"sck\":\"7\",\"mosi\":\"9\",\"miso\":\"8\",\"backlight\":\"-1\",\"dataPins\":[\"8\",\"16\",\"15\",\"18\",\"4\",\"5\",\"6\",\"7\",\"19\",\"20\",\"21\",\"22\",\"23\",\"24\",\"25\",\"26\"],\"touchIrq\":\"-1\",\"touchSda\":\"4\",\"touchScl\":\"5\",\"touchReset\":\"-1\",\"busy\":\"13\",\"extraCs0\":\"2\"}",
    "none", "")
NICE_GFX_BOARD_DESCRIPTION(SeeedReterminalSticky, "seeed-reterminal-sticky","Seeed reTerminal Sticky","SeeedReterminalStickyDisplay","esp32:esp32:esp32s3:PSRAM=opi,FlashSize=32M","NGFX_SEEED_RETERMINAL_STICKY", false,
    "{\"cs\":\"15\",\"dc\":\"16\",\"reset\":\"17\",\"sck\":\"13\",\"mosi\":\"14\",\"miso\":\"12\",\"backlight\":\"-1\",\"dataPins\":[\"8\",\"16\",\"15\",\"18\",\"4\",\"5\",\"6\",\"7\",\"19\",\"20\",\"21\",\"22\",\"23\",\"24\",\"25\",\"26\"],\"touchIrq\":\"-1\",\"touchSda\":\"4\",\"touchScl\":\"5\",\"touchReset\":\"-1\",\"busy\":\"18\",\"extraCs0\":\"-1\"}",
    "none", "硬件具有电容触摸；当前 NICE_GFX 导出使用实体按键，未接入该机型触摸协议。")
NICE_GFX_BOARD_DESCRIPTION(SeeedTrmnl75Diy, "seeed-trmnl-75-diy","Seeed TRMNL 7.5″ (OG) DIY Kit","SeeedTrmnl75DiyDisplay","esp32:esp32:XIAO_ESP32S3:PSRAM=opi,FlashSize=16M","NGFX_SEEED_750_BW", false,
    "{\"cs\":\"44\",\"dc\":\"10\",\"reset\":\"38\",\"sck\":\"7\",\"mosi\":\"9\",\"miso\":\"-1\",\"backlight\":\"-1\",\"dataPins\":[\"8\",\"16\",\"15\",\"18\",\"4\",\"5\",\"6\",\"7\",\"19\",\"20\",\"21\",\"22\",\"23\",\"24\",\"25\",\"26\"],\"touchIrq\":\"-1\",\"touchSda\":\"4\",\"touchScl\":\"5\",\"touchReset\":\"-1\",\"busy\":\"4\",\"extraCs0\":\"-1\"}",
    "none", "")
NICE_GFX_BOARD_DESCRIPTION(SeeedXiao75Panel, "seeed-xiao-75-panel","Seeed XIAO 7.5″ ePaper Panel","SeeedXiao75PanelDisplay","esp32:esp32:XIAO_ESP32C3","NGFX_SEEED_750_BW", false,
    "{\"cs\":\"3\",\"dc\":\"5\",\"reset\":\"2\",\"sck\":\"8\",\"mosi\":\"10\",\"miso\":\"9\",\"backlight\":\"-1\",\"dataPins\":[\"8\",\"16\",\"15\",\"18\",\"4\",\"5\",\"6\",\"7\",\"19\",\"20\",\"21\",\"22\",\"23\",\"24\",\"25\",\"26\"],\"touchIrq\":\"-1\",\"touchSda\":\"4\",\"touchScl\":\"5\",\"touchReset\":\"-1\",\"busy\":\"4\",\"extraCs0\":\"-1\"}",
    "none", "")
NICE_GFX_BOARD_DESCRIPTION(WaveshareTouchLcd4B, "waveshare-esp32-s3-touch-lcd-4b","Waveshare ESP32-S3-Touch-LCD-4B","WaveshareTouchLcd4B","esp32:esp32:esp32s3:FlashSize=16M,PSRAM=opi,PartitionScheme=huge_app","ST7701_480x480_RGB", false,
    "{\"cs\":\"-1\",\"dc\":\"-1\",\"reset\":\"-1\",\"sck\":\"-1\",\"mosi\":\"-1\",\"miso\":\"-1\",\"backlight\":\"4\",\"dataPins\":[\"40\",\"41\",\"42\",\"2\",\"1\",\"21\",\"8\",\"18\",\"45\",\"38\",\"39\",\"10\",\"11\",\"12\",\"13\",\"14\"],\"touchIrq\":\"-1\",\"touchSda\":\"47\",\"touchScl\":\"48\",\"touchReset\":\"-1\"}",
    "gt911", "应用负责初始化板载外设，并向显示预设提供 I²C 总线和面板命令回调。接线示例见 Waveshare4B。")
NICE_GFX_BOARD_DESCRIPTION(WioTerminal, "wio-terminal","Seeed Wio Terminal","WioTerminalDisplay","Seeeduino:samd:seeed_wio_terminal","ILI9341_240x320_SPI", false,
    "{\"cs\":\"69\",\"dc\":\"70\",\"reset\":\"71\",\"sck\":\"68\",\"mosi\":\"67\",\"miso\":\"66\",\"backlight\":\"72\",\"dataPins\":[\"8\",\"16\",\"15\",\"18\",\"4\",\"5\",\"6\",\"7\",\"19\",\"20\",\"21\",\"22\",\"23\",\"24\",\"25\",\"26\"],\"touchIrq\":\"-1\",\"touchSda\":\"4\",\"touchScl\":\"5\",\"touchReset\":\"-1\"}",
    "none", "")
NICE_GFX_BOARD_DESCRIPTION(XiaoRound, "xiao-round","XIAO ESP32S3 + Round Display","XiaoRoundDisplay","esp32:esp32:XIAO_ESP32S3","GC9A01_240x240_SPI", false,
    "{\"cs\":\"D1\",\"dc\":\"D3\",\"reset\":\"-1\",\"sck\":\"D8\",\"mosi\":\"D10\",\"miso\":\"D9\",\"backlight\":\"D6\",\"dataPins\":[\"8\",\"16\",\"15\",\"18\",\"4\",\"5\",\"6\",\"7\",\"19\",\"20\",\"21\",\"22\",\"23\",\"24\",\"25\",\"26\"],\"touchIrq\":\"D7\",\"touchSda\":\"D4\",\"touchScl\":\"D5\",\"touchReset\":\"-1\"}",
    "chsc6x", "")
NICE_GFX_BOARD_DESCRIPTION(XueersiEsp32, "xueersi-esp32","xueersi esp32","XueersiEsp32Display","esp32:esp32:esp32:FlashSize=4M,PartitionScheme=default","ST7735_128x160_SPI", false,
    "{\"cs\":\"5\",\"dc\":\"4\",\"reset\":\"-1\",\"sck\":\"18\",\"mosi\":\"23\",\"miso\":\"19\",\"backlight\":\"-1\",\"dataPins\":[\"8\",\"16\",\"15\",\"18\",\"4\",\"5\",\"6\",\"7\",\"19\",\"20\",\"21\",\"22\",\"23\",\"24\",\"25\",\"26\"],\"touchIrq\":\"-1\",\"touchSda\":\"4\",\"touchScl\":\"5\",\"touchReset\":\"-1\"}",
    "none", "")
NICE_GFX_BOARD_DESCRIPTION(SeeedXiaoEsp32S3Plus096, "seeed-xiao-096-ips","Seeed XIAO 0.96″ IPS Display (ESP32-S3)","SeeedXiaoEsp32S3Plus096Display","esp32:esp32:XIAO_ESP32S3_Plus:FlashSize=16M,PSRAM=opi","ST7789_80x160_SPI", false,
    "{\"cs\":\"3\",\"dc\":\"4\",\"reset\":\"13\",\"sck\":\"7\",\"mosi\":\"9\",\"miso\":\"-1\",\"backlight\":\"12\",\"dataPins\":[],\"touchIrq\":\"-1\",\"touchSda\":\"-1\",\"touchScl\":\"-1\",\"touchReset\":\"-1\"}",
    "none", "")
NICE_GFX_BOARD_DESCRIPTION(SeeedXiaoEsp32S3Plus114, "seeed-xiao-114-ips","Seeed XIAO 1.14″ IPS Display (ESP32-S3)","SeeedXiaoEsp32S3Plus114Display","esp32:esp32:XIAO_ESP32S3_Plus:FlashSize=16M,PSRAM=opi","ST7789_135x240_SPI", false,
    "{\"cs\":\"3\",\"dc\":\"4\",\"reset\":\"13\",\"sck\":\"7\",\"mosi\":\"9\",\"miso\":\"-1\",\"backlight\":\"12\",\"dataPins\":[],\"touchIrq\":\"-1\",\"touchSda\":\"-1\",\"touchScl\":\"-1\",\"touchReset\":\"-1\"}",
    "none", "")
NICE_GFX_BOARD_DESCRIPTION(SeeedXiaoEsp32S3Plus147, "seeed-xiao-147-touch","Seeed XIAO 1.47″ IPS Touch Display (ESP32-S3)","SeeedXiaoEsp32S3Plus147Display","esp32:esp32:XIAO_ESP32S3_Plus:FlashSize=16M,PSRAM=opi","JD9853A_172x320_SPI", false,
    "{\"cs\":\"3\",\"dc\":\"4\",\"reset\":\"13\",\"sck\":\"7\",\"mosi\":\"9\",\"miso\":\"-1\",\"backlight\":\"12\",\"extraCs0\":\"43\",\"dataPins\":[],\"touchIrq\":\"44\",\"touchSda\":\"5\",\"touchScl\":\"6\",\"touchReset\":\"-1\"}",
    "axs5106l", "")
NICE_GFX_BOARD_DESCRIPTION(Esp32P4XC5FunctionEvBoard, "esp32-p4x-c5-function-ev-board","ESP32-P4X-C5-Function-EV-Board","Esp32P4XC5FunctionEvBoardDisplay","esp32:esp32:esp32p4:ChipVariant=postv3,FlashSize=16M,PSRAM=enabled,PartitionScheme=app3M_fat9M_16MB,USBMode=hwcdc,CDCOnBoot=cdc","EK79007_1024x600_MIPI", false,
    "{\"cs\":\"-1\",\"dc\":\"-1\",\"reset\":\"27\",\"sck\":\"-1\",\"mosi\":\"-1\",\"miso\":\"-1\",\"backlight\":\"26\",\"dataPins\":[\"-1\",\"-1\",\"-1\",\"-1\",\"-1\",\"-1\",\"-1\",\"-1\",\"-1\",\"-1\",\"-1\",\"-1\",\"-1\",\"-1\",\"-1\",\"-1\"],\"touchSda\":\"7\",\"touchScl\":\"8\",\"touchReset\":\"-1\",\"touchIrq\":\"-1\"}",
    "gt911", "ESP32P4X（v3.00+），使用 GPIO27 复位液晶，GPIO26 控制背光。屏幕转接板须接 5 V。\nGT911 使用 SDA7/SCL8，X/Y 均镜像，库的 beginTouch() 会识别 0x5D 或 0x14。原配屏及触点位置已在 ESP32P4X v3.2 实板验证。\nArduino 导出的原配 RGB565 配置在兼容 SDK 上使用库的 MIPI 三缓冲。固定 90° 竖屏与自适应方向复用原生转场合成。")
NICE_GFX_BOARD_DESCRIPTION(WifiduinoS31, "wifiduino-s31","Wifiduino S31 V1.2 + EP28062S","WifiduinoS31Display","esp32:esp32:esp32s31:FlashSize=16M,CDCOnBoot=default","ST7701_EP28062S", false,
    "{\"cs\":\"25\",\"sck\":\"8\",\"mosi\":\"34\",\"reset\":\"33\",\"backlight\":\"42\",\"pclk\":\"40\",\"hsync\":\"35\",\"vsync\":\"38\",\"de\":\"44\",\"dataPins\":[\"9\",\"10\",\"11\",\"12\",\"13\",\"14\",\"15\",\"16\",\"17\",\"18\",\"19\",\"20\",\"21\",\"22\",\"23\",\"24\"],\"touchSda\":\"6\",\"touchScl\":\"7\",\"touchReset\":\"33\",\"touchIrq\":\"-1\"}",
    "gt911", "V1.2 carrier with the EP28062S RGB adapter. LCD and touch share reset; the touch product ID observed at 0x5D is 963.")
