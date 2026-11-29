# Component animation gallery

Open `AnimationGallery.ino` with the current NICE_GFX library installed. `project.gfx.json` is the editable source, and the generated `ui.h` checks the library's [UI resource version](../../../src/UI/Compiled.h).

The source project targets an ESP32-S3 with an ILI9341 240×320 SPI screen. Check the constructor pins in `Hardware.h` and the touch configuration in `TouchAdapter.h` against your wiring. The animation runs in the `pollUi` loop alongside input and tiled display transfers.

To regenerate the resources, import `project.gfx.json` into a compatible version of NICE GFX Studio and export `ui.h`. With the `@nice-gfx/html-ui` compiler, run `gfx-ui build project.gfx.json --out generated` in this directory and copy `generated/ui.h` beside the sketch.
