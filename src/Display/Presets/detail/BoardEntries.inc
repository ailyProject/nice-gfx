// Stable public slots. Append new boards after the last slot.
// Name, slot, support, width, height, rotation, frequency, display pins, touch wiring.
NICE_GFX_BOARD(AiVox, 0, Unsupported, 0, 0, 0, 40000000,
    (BoardPins{-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1}}), (BoardTouchWiring{-1, -1, -1, -1, 46}))
NICE_GFX_BOARD(CubicCoreCar, 1, Unsupported, 128, 64, 0, 100000,
    (BoardPins{-1, -1, -1, -1, -1, -1, -1, -1, 21, 22, -1, {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1}}), (BoardTouchWiring{-1, -1, -1, -1, 46}))
NICE_GFX_BOARD(CustomSpi, 2, Ready, 240, 320, 0, 40000000,
    (BoardPins{10, 9, 8, 12, 11, 13, -1, -1, -1, -1, -1, {8, 16, 15, 18, 4, 5, 6, 7, 19, 20, 21, 22, 23, 24, 25, 26}}), (BoardTouchWiring{4, 5, -1, -1, 46}))
NICE_GFX_BOARD(UnihikerK10, 3, Pending, 240, 320, 0, 40000000,
    (BoardPins{14, 13, -1, 12, 21, -1, -1, -1, -1, -1, -1, {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1}}), (BoardTouchWiring{-1, -1, -1, -1, 46}))
NICE_GFX_BOARD(EspMosaico, 4, Ready, 480, 480, 0, 40000000,
    (BoardPins{50, -1, 44, 42, -1, -1, -1, -1, -1, -1, -1, {36, 51, 35, 9, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1}}), (BoardTouchWiring{56, 3, -1, 6, 90}))
NICE_GFX_BOARD(Esp32S31Korvo1, 5, Ready, 800, 480, 0, 40000000,
    (BoardPins{-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, {8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 33, 34, 35, 36}}), (BoardTouchWiring{0, 1, -1, -1, 20}))
NICE_GFX_BOARD(Esp32, 6, Ready, 240, 320, 0, 40000000,
    (BoardPins{5, 2, 4, 18, 23, 19, -1, -1, -1, -1, -1, {8, 16, 15, 18, 4, 5, 6, 7, 19, 20, 21, 22, 23, 24, 25, 26}}), (BoardTouchWiring{4, 5, -1, -1, 46}))
NICE_GFX_BOARD(Esp32S3Ili9341, 7, Ready, 240, 320, 0, 40000000,
    (BoardPins{10, 9, 8, 12, 11, 13, -1, -1, -1, -1, -1, {8, 16, 15, 18, 4, 5, 6, 7, 19, 20, 21, 22, 23, 24, 25, 26}}), (BoardTouchWiring{4, 5, -1, -1, 46}))
NICE_GFX_BOARD(HeltecWiFiLoRa32V3, 8, Unsupported, 128, 64, 0, 400000,
    (BoardPins{-1, -1, 21, -1, -1, -1, -1, -1, 17, 18, -1, {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1}}), (BoardTouchWiring{-1, -1, -1, -1, 46}))
NICE_GFX_BOARD(Jc1060P470CIWY, 9, Ready, 1024, 600, 0, 40000000,
    (BoardPins{-1, -1, 5, -1, -1, -1, 23, -1, -1, -1, -1, {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1}}), (BoardTouchWiring{7, 8, -1, -1, 93}))
NICE_GFX_BOARD(Jc4880P443CIW, 10, Ready, 480, 800, 0, 40000000,
    (BoardPins{-1, -1, 5, -1, -1, -1, 23, -1, -1, -1, -1, {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1}}), (BoardTouchWiring{7, 8, 22, 21, 93}))
NICE_GFX_BOARD(LilygoTDisplayS3, 11, Unsupported, 170, 320, 0, 40000000,
    (BoardPins{6, 7, 5, -1, -1, -1, 38, 15, -1, -1, -1, {39, 40, 41, 42, 45, 46, 47, 48, -1, -1, -1, -1, -1, -1, -1, -1}}), (BoardTouchWiring{-1, -1, -1, -1, 46}))
NICE_GFX_BOARD(Linkbit213Tricolor, 12, Unsupported, 122, 250, 0, 4000000,
    (BoardPins{2, 3, 1, 6, 7, -1, -1, -1, -1, -1, 0, {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1}}), (BoardTouchWiring{-1, -1, -1, -1, 46}))
NICE_GFX_BOARD(Linkbit, 13, Unsupported, 104, 212, 0, 40000000,
    (BoardPins{2, 3, 1, 6, 7, -1, -1, -1, -1, -1, 0, {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1}}), (BoardTouchWiring{-1, -1, -1, -1, 46}))
NICE_GFX_BOARD(M5AtomS3, 14, Pending, 128, 128, 0, 40000000,
    (BoardPins{15, 33, 34, 17, 21, -1, 16, -1, -1, -1, -1, {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1}}), (BoardTouchWiring{-1, -1, -1, -1, 46}))
NICE_GFX_BOARD(M5Cardputer, 15, Unsupported, 240, 135, 1, 40000000,
    (BoardPins{37, 34, 33, 36, 35, -1, 38, -1, -1, -1, -1, {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1}}), (BoardTouchWiring{-1, -1, -1, -1, 46}))
NICE_GFX_BOARD(M5Core, 16, Unsupported, 320, 240, 0, 40000000,
    (BoardPins{14, 27, 33, 18, 23, 19, 32, -1, -1, -1, -1, {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1}}), (BoardTouchWiring{-1, -1, -1, -1, 46}))
NICE_GFX_BOARD(M5Core2, 17, Unsupported, 320, 240, 0, 40000000,
    (BoardPins{5, 15, -1, 18, 23, 38, -1, -1, -1, -1, -1, {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1}}), (BoardTouchWiring{-1, -1, -1, -1, 46}))
NICE_GFX_BOARD(M5CoreInk, 18, Unsupported, 200, 200, 0, 40000000,
    (BoardPins{9, 15, 0, 18, 23, 34, -1, -1, -1, -1, 4, {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1}}), (BoardTouchWiring{-1, -1, -1, -1, 46}))
NICE_GFX_BOARD(M5CoreS3, 19, Unsupported, 320, 240, 0, 40000000,
    (BoardPins{3, 35, -1, 36, 37, 35, -1, -1, -1, -1, -1, {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1}}), (BoardTouchWiring{-1, -1, -1, -1, 46}))
NICE_GFX_BOARD(M5Dial, 20, Pending, 240, 240, 0, 80000000,
    (BoardPins{7, 4, 8, 6, 5, -1, 9, -1, -1, -1, -1, {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1}}), (BoardTouchWiring{-1, -1, -1, -1, 46}))
NICE_GFX_BOARD(M5DinMeter, 21, Unsupported, 135, 240, 0, 40000000,
    (BoardPins{7, 4, 8, 6, 5, -1, 9, -1, -1, -1, -1, {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1}}), (BoardTouchWiring{-1, -1, -1, -1, 46}))
NICE_GFX_BOARD(M5Fire, 22, Unsupported, 320, 240, 0, 40000000,
    (BoardPins{14, 27, 33, 18, 23, 19, 32, -1, -1, -1, -1, {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1}}), (BoardTouchWiring{-1, -1, -1, -1, 46}))
NICE_GFX_BOARD(M5Paper, 23, Unsupported, 960, 540, 0, 40000000,
    (BoardPins{15, -1, 23, 14, 12, 13, -1, -1, -1, -1, 27, {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1}}), (BoardTouchWiring{-1, -1, -1, -1, 46}))
NICE_GFX_BOARD(M5Station, 24, Unsupported, 240, 135, 1, 40000000,
    (BoardPins{5, 19, 15, 18, 23, -1, -1, -1, -1, -1, -1, {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1}}), (BoardTouchWiring{-1, -1, -1, -1, 46}))
NICE_GFX_BOARD(M5StickCPlus, 25, Unsupported, 135, 240, 0, 40000000,
    (BoardPins{5, 23, 18, 13, 15, 14, -1, -1, -1, -1, -1, {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1}}), (BoardTouchWiring{-1, -1, -1, -1, 46}))
NICE_GFX_BOARD(M5StickCPlus2, 26, Unsupported, 135, 240, 0, 40000000,
    (BoardPins{5, 14, 12, 13, 15, -1, 27, -1, -1, -1, -1, {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1}}), (BoardTouchWiring{-1, -1, -1, -1, 46}))
NICE_GFX_BOARD(M5StickC, 27, Unsupported, 80, 160, 0, 27000000,
    (BoardPins{5, 23, 18, 13, 15, 14, -1, -1, -1, -1, -1, {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1}}), (BoardTouchWiring{-1, -1, -1, -1, 46}))
NICE_GFX_BOARD(M5Tab5, 28, Unsupported, 720, 1280, 0, 40000000,
    (BoardPins{-1, -1, -1, -1, -1, -1, 22, -1, -1, -1, -1, {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1}}), (BoardTouchWiring{-1, -1, -1, -1, 46}))
NICE_GFX_BOARD(M5Tough, 29, Unsupported, 320, 240, 0, 40000000,
    (BoardPins{5, 15, -1, 18, 23, 38, -1, -1, -1, -1, -1, {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1}}), (BoardTouchWiring{-1, -1, -1, -1, 46}))
NICE_GFX_BOARD(MPython2, 30, Unsupported, 128, 64, 0, 400000,
    (BoardPins{-1, -1, -1, -1, -1, -1, -1, -1, 23, 22, -1, {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1}}), (BoardTouchWiring{-1, -1, -1, -1, 46}))
NICE_GFX_BOARD(MPython3, 31, Unsupported, 320, 172, 1, 40000000,
    (BoardPins{34, 35, -1, 36, 37, -1, 33, -1, -1, -1, -1, {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1}}), (BoardTouchWiring{-1, -1, -1, -1, 46}))
NICE_GFX_BOARD(OjBadge, 32, Pending, 240, 240, 0, 40000000,
    (BoardPins{13, 14, 11, 12, 10, -1, 16, -1, 6, 7, -1, {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1}}), (BoardTouchWiring{-1, -1, -1, -1, 46}))
NICE_GFX_BOARD(OjEasyVoiceLab, 33, Unsupported, 0, 0, 0, 400000,
    (BoardPins{-1, -1, -1, -1, -1, -1, -1, -1, 11, 12, -1, {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1}}), (BoardTouchWiring{-1, -1, -1, -1, 46}))
NICE_GFX_BOARD(OjAiotKitLcd, 34, Ready, 240, 240, 0, 40000000,
    (BoardPins{44, 43, -1, 21, 47, -1, -1, -1, -1, -1, -1, {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1}}), (BoardTouchWiring{-1, -1, -1, -1, 46}))
NICE_GFX_BOARD(OjAiotKitOled, 35, Unsupported, 0, 0, 0, 400000,
    (BoardPins{-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1}}), (BoardTouchWiring{-1, -1, -1, -1, 46}))
NICE_GFX_BOARD(OjEsp32S3Basic, 36, Ready, 240, 240, 0, 40000000,
    (BoardPins{44, 43, -1, 21, 47, -1, -1, -1, -1, -1, -1, {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1}}), (BoardTouchWiring{-1, -1, -1, -1, 46}))
NICE_GFX_BOARD(OjOjoy, 37, Ready, 480, 480, 0, 40000000,
    (BoardPins{45, -1, 7, 17, 8, -1, -1, -1, -1, -1, -1, {8, 16, 15, 18, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1}}), (BoardTouchWiring{21, 47, 48, 10, 46}))
NICE_GFX_BOARD(Rp2040, 38, Ready, 240, 320, 0, 40000000,
    (BoardPins{17, 20, 21, 18, 19, 16, -1, -1, -1, -1, -1, {8, 16, 15, 18, 4, 5, 6, 7, 19, 20, 21, 22, 23, 24, 25, 26}}), (BoardTouchWiring{4, 5, -1, -1, 46}))
NICE_GFX_BOARD(SeeedGroveBeginnerKit, 39, Unsupported, 128, 64, 0, 400000,
    (BoardPins{-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1}}), (BoardTouchWiring{-1, -1, -1, -1, 46}))
NICE_GFX_BOARD(SeeedEe02Spectra133, 40, Ready, 1200, 1600, 0, 4000000,
    (BoardPins{44, 10, 38, 7, 9, -1, -1, -1, -1, -1, 4, {8, 16, 15, 18, 4, 5, 6, 7, 19, 20, 21, 22, 23, 24, 25, 26}}), (BoardTouchWiring{4, 5, -1, -1, 46}))
NICE_GFX_BOARD(SeeedEe03103, 41, Ready, 1872, 1404, 0, 4000000,
    (BoardPins{44, -1, 38, 7, 9, 8, -1, -1, -1, -1, 4, {8, 16, 15, 18, 4, 5, 6, 7, 19, 20, 21, 22, 23, 24, 25, 26}}), (BoardTouchWiring{4, 5, -1, -1, 46}))
NICE_GFX_BOARD(SeeedEe0475, 42, Ready, 800, 480, 0, 4000000,
    (BoardPins{44, 10, 38, 7, 9, -1, -1, -1, -1, -1, 4, {8, 16, 15, 18, 4, 5, 6, 7, 19, 20, 21, 22, 23, 24, 25, 26}}), (BoardTouchWiring{4, 5, -1, -1, 46}))
NICE_GFX_BOARD(SeeedEe0575, 43, Ready, 800, 480, 0, 4000000,
    (BoardPins{44, 10, 38, 7, 9, -1, -1, -1, -1, -1, 4, {8, 16, 15, 18, 4, 5, 6, 7, 19, 20, 21, 22, 23, 24, 25, 26}}), (BoardTouchWiring{4, 5, -1, -1, 46}))
NICE_GFX_BOARD(SeeedReterminalE1001, 44, Ready, 800, 480, 0, 4000000,
    (BoardPins{10, 11, 12, 7, 9, 8, -1, -1, -1, -1, 13, {8, 16, 15, 18, 4, 5, 6, 7, 19, 20, 21, 22, 23, 24, 25, 26}}), (BoardTouchWiring{4, 5, -1, -1, 46}))
NICE_GFX_BOARD(SeeedReterminalE1002, 45, Ready, 800, 480, 0, 4000000,
    (BoardPins{10, 11, 12, 7, 9, 8, -1, -1, -1, -1, 13, {8, 16, 15, 18, 4, 5, 6, 7, 19, 20, 21, 22, 23, 24, 25, 26}}), (BoardTouchWiring{4, 5, -1, -1, 46}))
NICE_GFX_BOARD(SeeedReterminalE1003, 46, Ready, 1404, 1872, 1, 4000000,
    (BoardPins{10, -1, 12, 7, 9, 8, -1, -1, -1, -1, 13, {8, 16, 15, 18, 4, 5, 6, 7, 19, 20, 21, 22, 23, 24, 25, 26}}), (BoardTouchWiring{4, 5, -1, -1, 46}))
NICE_GFX_BOARD(SeeedReterminalE1004, 47, Ready, 1200, 1600, 0, 4000000,
    (BoardPins{10, 11, 38, 7, 9, 8, -1, -1, -1, -1, 13, {8, 16, 15, 18, 4, 5, 6, 7, 19, 20, 21, 22, 23, 24, 25, 26}}), (BoardTouchWiring{4, 5, -1, -1, 46}))
NICE_GFX_BOARD(SeeedReterminalSticky, 48, Ready, 800, 480, 2, 4000000,
    (BoardPins{15, 16, 17, 13, 14, 12, -1, -1, -1, -1, 18, {8, 16, 15, 18, 4, 5, 6, 7, 19, 20, 21, 22, 23, 24, 25, 26}}), (BoardTouchWiring{4, 5, -1, -1, 46}))
NICE_GFX_BOARD(SeeedTrmnl75Diy, 49, Ready, 800, 480, 0, 4000000,
    (BoardPins{44, 10, 38, 7, 9, -1, -1, -1, -1, -1, 4, {8, 16, 15, 18, 4, 5, 6, 7, 19, 20, 21, 22, 23, 24, 25, 26}}), (BoardTouchWiring{4, 5, -1, -1, 46}))
NICE_GFX_BOARD(SeeedXiao75Panel, 50, Ready, 800, 480, 0, 4000000,
    (BoardPins{3, 5, 2, 8, 10, 9, -1, -1, -1, -1, 4, {8, 16, 15, 18, 4, 5, 6, 7, 19, 20, 21, 22, 23, 24, 25, 26}}), (BoardTouchWiring{4, 5, -1, -1, 46}))
NICE_GFX_BOARD(WaveshareTouchLcd4B, 51, Ready, 480, 480, 0, 16000000,
    (BoardPins{-1, -1, -1, -1, -1, -1, 4, -1, -1, -1, -1, {40, 41, 42, 2, 1, 21, 8, 18, 45, 38, 39, 10, 11, 12, 13, 14}}), (BoardTouchWiring{47, 48, -1, -1, 93}))
NICE_GFX_BOARD(WioTerminal, 52, Ready, 320, 240, 3, 40000000,
    (BoardPins{69, 70, 71, 68, 67, 66, 72, -1, -1, -1, -1, {8, 16, 15, 18, 4, 5, 6, 7, 19, 20, 21, 22, 23, 24, 25, 26}}), (BoardTouchWiring{4, 5, -1, -1, 46}))
NICE_GFX_BOARD(XiaoRound, 53, Ready, 240, 240, 0, 40000000,
    (BoardPins{2, 4, -1, 7, 9, 8, 43, -1, -1, -1, -1, {8, 16, 15, 18, 4, 5, 6, 7, 19, 20, 21, 22, 23, 24, 25, 26}}), (BoardTouchWiring{5, 6, -1, 44, 46}))
NICE_GFX_BOARD(XueersiEsp32, 54, Ready, 160, 128, 3, 27000000,
    (BoardPins{5, 4, -1, 18, 23, 19, -1, -1, -1, -1, -1, {8, 16, 15, 18, 4, 5, 6, 7, 19, 20, 21, 22, 23, 24, 25, 26}}), (BoardTouchWiring{4, 5, -1, -1, 46}))
NICE_GFX_BOARD(SeeedXiaoEsp32S3Plus096, 55, Ready, 80, 160, 2, 10000000,
    (BoardPins{3, 4, 13, 7, 9, -1, 12, -1, -1, -1, -1, {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1}}), (BoardTouchWiring{-1, -1, -1, -1, 46}))
NICE_GFX_BOARD(SeeedXiaoEsp32S3Plus114, 56, Ready, 135, 240, 0, 50000000,
    (BoardPins{3, 4, 13, 7, 9, -1, 12, -1, -1, -1, -1, {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1}}), (BoardTouchWiring{-1, -1, -1, -1, 46}))
NICE_GFX_BOARD(SeeedXiaoEsp32S3Plus147, 57, Ready, 172, 320, 0, 50000000,
    (BoardPins{3, 4, 13, 7, 9, -1, 12, -1, -1, -1, -1, {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1}}), (BoardTouchWiring{5, 6, -1, 44, 99}))
NICE_GFX_BOARD(Esp32P4XC5FunctionEvBoard, 58, Ready, 1024, 600, 0, 40000000,
    (BoardPins{-1, -1, 27, -1, -1, -1, 26, -1, -1, -1, -1, {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1}}), (BoardTouchWiring{7, 8, -1, -1, 93}))
NICE_GFX_BOARD(WifiduinoS31, 59, Ready, 480, 640, 0, 572UL * 672 * 60,
    (BoardPins{25, -1, 33, 8, 34, -1, 42, -1, -1, -1, -1, {9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24}}), (BoardTouchWiring{6, 7, 33, -1, 93}))
