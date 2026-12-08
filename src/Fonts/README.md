# 字体选择

`<NICE_GFX.h>` 内置并默认选用 `GfxMonoLatin16`。它来自 [Source Han Mono 1.002](https://github.com/adobe-fonts/source-han-mono/releases/tag/1.002) 的 `SourceHanMonoSC-Regular`，裁剪为可打印 ASCII 和 `°`，按 11×16 字符格生成灰度及 AVR 单色位图。[SIL OFL 1.1 许可](licenses/SourceHanMono-OFL-1.1.md)。屏幕和每个 Sprite 独立选字；`setFont(nullptr)` 清除选择。禁用内置字模的 IDF 构建仍以空字体启动。

## 其他字体

Arduino：把 `nice_gfx_fonts` 与 `nice_gfx` 并列放入草图簿的 `libraries` 目录。ESP-IDF：将两者作为组件引入，并把 `nice_gfx_fonts` 加入应用组件的 `REQUIRES`。

```cpp
#include <NICE_GFX.h>
#include <NICE_Font_GfxSansCN16.h>

void drawLabel(NICE_GFX &gfx) {
  gfx.setFont(nice_gfx::fonts::GfxSansCN16);
  gfx.drawString("温度", 8, 8);
}
```

每款扩展字体对应一个 `NICE_Font_字体名.h`，只编译显式引入的字模。无需注册、文件系统或动态加载。大型中文字库适用于有足够 Flash 的非 AVR 平台。

扩展库的五个系列与七档字号见[字体使用指南](../../FONTS.md)。旧字体名不提供兼容头，请按扩展库中的 `Migration.md` 同时替换 include 和字体对象；自带的 `MonoFont` 子集不受影响。
