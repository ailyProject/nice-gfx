# NICE_GFX 字体使用指南

**只显示英文和数字，不用安装字体包。** 需要中文或其他字形时，再安装 `nice_gfx_fonts`。选字遵循同一条规则：用 `#include` 引入字体，用 `setFont()` 选择当前绘图对象使用的字体。

| 用途 | 需要包含的头文件 | 传给 `setFont()` 的对象 |
| --- | --- | --- |
| 内置英文、数字和标点 | `<NICE_GFX.h>` | `nice_gfx::fonts::GfxMonoLatin16` |
| 较大的英文标签 | 另加 `<NICE_Font_GfxMonoLatin24.h>` | `nice_gfx::fonts::GfxMonoLatin24` |
| 中文标签 | 另加 `<NICE_Font_GfxSansCN16.h>` | `nice_gfx::fonts::GfxSansCN16` |

## 使用内置字体

显示对象和 Sprite 创建时默认选用 `GfxMonoLatin16`，即思源等宽 SC Regular 的英文子集：11×16 像素，包含可打印 ASCII 和 `°`。灰度位图占 9,216 字节（AVR 单色位图 3,072 字节），另有 192 字节索引。无需调用 `setFont()`；`setFont(nullptr)` 仍可清除选择。ESP-IDF 显式禁用内置字体时默认不选字。

```cpp
#include <NICE_GFX.h>

void drawStatus(NICE_GFX &gfx) {
  gfx.drawString("Ready", 8, 8);
}
```

## 按需使用中文或其他字体

扩展库提供五个系列：`GfxSansCN`（思源黑体）、`GfxSerifCN`（思源宋体）、`GfxMonoSansCN`（思源等宽黑体，简中）、`GfxMonoLatin`（思源等宽英文子集）、`GfxSevenSegment`（原创仪表数字）。每个系列均提供 **14、16、20、24、28、32、36 px**。中英文网格对齐可包含 `<NICE_Font_GfxMonoSansCN24.h>` 并选用 `nice_gfx::fonts::GfxMonoSansCN24`；此时汉字宽 24 px，可打印 ASCII 宽 16 px。

1. **安装扩展库**。Arduino：将 `nice_gfx_fonts` 与 `nice_gfx` 并列放入草图簿的 `libraries` 目录。ESP-IDF：将两个目录作为组件引入，在应用组件的 `REQUIRES` 中加入 `nice_gfx_fonts`。
2. **按名字引入字体**。在扩展库的 `src` 目录找到需要的 `NICE_Font_字体名.h`，在使用它的源文件里包含这个头文件。未引入的字体不会参与编译，不需要注册字体或上传字库文件。
3. **选择字体并绘制 UTF-8 文本**。例如：

```cpp
#include <NICE_GFX.h>
#include <NICE_Font_GfxSansCN16.h>

void drawTemperature(NICE_GFX &gfx) {
  gfx.setFont(nice_gfx::fonts::GfxSansCN16);
  gfx.drawString("温度 25°C", 8, 8);
}
```

中文黑体默认使用 16 级灰度平滑笔画边缘，建议在彩屏上用原生字号显示。16 px 完整字模约 943 KiB（不含索引）。单色屏或 Flash 受限工程可统一设置编译参数 `-DNICE_GFX_SANS_CN_MONO=1`，仅编译约 236 KiB 的单色字模，不必改动 `setFont()`。

**切换和排查：** 再次调用 `setFont()` 即可切换；`setFont(nullptr)` 会清除选择。屏幕和每个 Sprite 独立选字：如果文字画在 Sprite 上，请调用 `sprite.setFont(...)`，只给 `gfx` 选字不会生效。大型中文字库不适用于 AVR，Flash 紧张时可使用项目自带的字形子集。

**旧项目迁移：** 扩展库 2.0 不保留淘汰字体的别名。按扩展库中的 `Migration.md` 同时替换头文件和 `setFont()` 的字体对象；生成 UI 应同步更新工程字体配置和导出代码，重新检查排版。项目自带的字形子集不必替换。
