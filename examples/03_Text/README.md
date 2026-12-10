# Font descriptor examples

Only `GfxMonoLatin16` comes with NICE_GFX. For sketches including `NICE_Font_*.h`, install the optional `nice_gfx_fonts` library alongside NICE_GFX. All sketches select
Flash-resident `MonoFont` objects with `setFont()`; no font files or build
flags are required.

- Font_Demo_1 and Print_Smooth_Font demonstrate print streams, wrapping,
  colors, backgrounds and integer scaling.
- Font_Demo_2 demonstrates alignment, measurements and padded numeric updates.
- Font_Demo_3 demonstrates reusable Sprites and transparent compositing.
- Font_Demo_4 creates a tightly sized text Sprite, pushes it and releases it.
- Unicode_test demonstrates UTF-8 Chinese text and direct Unicode glyphs.
- Smooth_font_gradient demonstrates transparent text over gradient graphics.
- Smooth_font_reading_Display samples a background color to choose contrast,
  then renders text while preserving the existing graphics.
- [ESP32_Smooth_Font_SD](../espressif/ESP32_Smooth_Font_SD/ESP32_Smooth_Font_SD.ino) reads UTF-8 text from `font-demo.txt` on a card. Its font stays in
  Flash. Change `SD_CS` to match your hardware.

`GfxSansCN` and `GfxSerifCN` use four-bit coverage. Flash-constrained builds
can select one-bit Sans glyphs project-wide with `-DNICE_GFX_SANS_CN_MONO=1`.
`GfxMonoLatin` uses four-bit coverage on non-AVR
targets and one-bit glyphs on AVR. Each face has seven native cell heights.
