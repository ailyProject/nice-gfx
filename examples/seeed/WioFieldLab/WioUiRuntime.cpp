// This sketch uses physical buttons and a tile buffer on its ILI9341 SPI display.
// Compile the installed runtime with only the rendering paths the board uses.
#define NICE_GFX_UI_ENABLE_TEXT_INPUT 0
#define NICE_GFX_UI_BACKEND_FRAME_COMPOSITION 0
// Arduino also compiles the default library. A private namespace lets the
// linker discard that implementation without changing any other sketch.
#define htmlui wio_fieldlab_ui
#include <UI/View.cpp>
#include <UI/Image.cpp>
#undef htmlui
