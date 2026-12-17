#pragma once

#include "Gfx.h"

// A RAM drawing surface. Each row starts on a byte boundary. RGB565 uses
// display byte order, RGB332 uses one byte, and smaller indices are MSB first.
class GFX_Sprite : public NICE_GFX {
 public:
  explicit GFX_Sprite(NICE_GFX *display);
  ~GFX_Sprite() override;

  void *setColorDepth(int8_t bits);
  int8_t getColorDepth();
  void *createSprite(int16_t width, int16_t height, uint8_t frames = 1);
  void deleteSprite();
  bool created();
  void *getPointer();                 // Base of the allocation (frame 1).
  void *frameBuffer(int8_t number);   // Select frame 1 or 2 and return its address.
  int16_t width() override;
  int16_t height() override;

  // One-bit surfaces can change drawing axes without rearranging the buffer.
  void setRotation(uint8_t quarterTurns);
  uint8_t getRotation();
  void setBitmapColor(uint16_t foreground, uint16_t background);
  void createPalette(uint16_t *ram, uint8_t count = 16);
  void createPalette(const uint16_t *flash = nullptr, uint8_t count = 16);
  void setPaletteColor(uint8_t index, uint16_t color);
  uint16_t getPaletteColor(uint8_t index);

  void drawPixel(int32_t x, int32_t y, uint32_t color) override;
  uint16_t readPixel(int32_t x, int32_t y) override;
  uint16_t readPixelValue(int32_t x, int32_t y);  // RGB565, RGB332, index or bit.
  void fillRect(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t color) override;
  void fillSprite(uint32_t color);
  void setScrollRect(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t gap = GFX_BLACK);
  void scroll(int16_t dx, int16_t dy = 0);

  // Inclusive bounds. Writes wrap around the selected region in row order.
  void setWindow(int32_t left, int32_t top, int32_t right, int32_t bottom) override;
  void pushColor(uint16_t color) override;
  void pushColor(uint16_t color, uint32_t count);
  void writeColor(uint16_t encoded);  // Already in framebuffer format.

  // By default 8/16-bit destinations import RGB565, packed ones import
  // their own format. Use sourceBits=8 to pass RGB332 bytes directly.
  void pushImage(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t *ram, uint8_t sourceBits = 0);
  void pushImage(int32_t x, int32_t y, int32_t w, int32_t h, const uint16_t *flash);
  void pushSprite(int32_t x, int32_t y);
  void pushSprite(int32_t x, int32_t y, uint16_t key);
  bool pushSprite(int32_t x, int32_t y, int32_t sx, int32_t sy, int32_t w, int32_t h);
  bool pushToSprite(GFX_Sprite *target, int32_t x, int32_t y);
  bool pushToSprite(GFX_Sprite *target, int32_t x, int32_t y, uint16_t key);

  // Positive angles turn clockwise around the source and target pivots.
  bool pushRotated(int16_t degrees, uint32_t key = 0x00FFFFFF);
  bool pushRotated(GFX_Sprite *target, int16_t degrees, uint32_t key = 0x00FFFFFF);
  bool getRotatedBounds(int16_t degrees, int16_t *left, int16_t *top, int16_t *right, int16_t *bottom);
  bool getRotatedBounds(GFX_Sprite *target, int16_t degrees,
                        int16_t *left, int16_t *top, int16_t *right, int16_t *bottom);
  void getRotatedBounds(int16_t degrees, int16_t w, int16_t h, int16_t pivotX, int16_t pivotY,
                        int16_t *left, int16_t *top, int16_t *right, int16_t *bottom);

 protected:
  bool supportsTextCoverage() const override { return depth_ >= 8; }

 private:
  void begin_nin_write() override {}
  void end_nin_write() override {}

  struct Area { int32_t x, y, w, h; };
  NICE_GFX *display_;
  uint8_t *base_ = nullptr;
  uint8_t *page_ = nullptr;
  size_t pitch_ = 0;
  size_t pageBytes_ = 0;
  uint8_t pages_ = 1;
  uint8_t depth_ = 16;
  uint16_t palette_[16] = {};

  Area window_ = {};
  int32_t nextX_ = 0, nextY_ = 0;
  Area scrollArea_ = {};
  uint16_t gap_ = 0;

  void resetAxes(uint8_t quarterTurns);
  bool clip(Area area, nice_gfx::ClippedRect &visible) const;
  Area physical(Area logical) const;
  uint16_t encode(uint32_t color);
  uint16_t expand(uint16_t value) const;
  uint16_t sample(int32_t x, int32_t y) const;
  void store(int32_t x, int32_t y, uint16_t value);
  void paint(Area area, uint16_t value);
  void stream(uint16_t value, uint32_t count);
  void blit(Area area, const void *data, uint8_t bits, bool flash, bool native);
  void movePixels(Area area, int32_t dx, int32_t dy);
  bool presentRegion(int32_t x, int32_t y, Area source, int32_t key);
  bool boundsOn(NICE_GFX *target, int16_t degrees, int16_t *left, int16_t *top, int16_t *right, int16_t *bottom);
  bool project(NICE_GFX *target, GFX_Sprite *memory, int16_t degrees, uint32_t key);
};
