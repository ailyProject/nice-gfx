// NICE_GFX public drawing and display API.
#if !defined(_NICE_GFXH_)
#define _NICE_GFXH_

#include "../Core/Version.h"
#define NICE_GFX_ANTIALIASING_VERSION 1

#define UTF8_SWITCH 2
#define PSRAM_ENABLE 3
#define NICE_GFX_FEATURES 1  // Bit 0 indicates viewport support.

#include "../Core/Platform.h"
#if defined(CONFIG_IDF_TARGET_ESP32S31)
#include "../Platform/ESP32/Memory/S31FlashImageCache.h"
#endif
#include "../Core/TextWriter.h"
#include "../Fonts/FontStorage.h"
#include <stddef.h>
#include <stdint.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#if NICE_GFX_NATIVE_IDF
#include <string>
#endif
#include "../Fonts/FontOptions.h"
#include "Icon.h"
#include "../Fonts/Monospace.h"
#include "../Display/BacklightOutput.h"
#include "../Display/Panel.h"
#include "../Drivers/Touch/TouchController.h"
#include "../Core/Geometry.h"
#include "../Display/DisplayAccess.h"

namespace nice_gfx { struct TextGlyph; struct TextRasterClip; namespace detail { struct DisplayAccess; } }

class NICE_GFX;
namespace nice_gfx {
struct InlineGlyphProvider {
  // Positive: square color glyph ID; zero: use the font; negative: zero-width.
  int16_t (*lookup)(uint32_t scalar);
  void (*paint)(NICE_GFX &target, int16_t id, int32_t x, int32_t y, int16_t side);
};
}

// Datum values encode three horizontal alignments per vertical anchor.
#define TL_DATUM 0
#define TC_DATUM 1
#define TR_DATUM 2
#define ML_DATUM 3
#define CL_DATUM ML_DATUM
#define MC_DATUM 4
#define CC_DATUM MC_DATUM
#define MR_DATUM 5
#define CR_DATUM MR_DATUM
#define BL_DATUM 6
#define BC_DATUM 7
#define BR_DATUM 8
#define L_BASELINE  9
#define C_BASELINE 10
#define R_BASELINE 11

// Public RGB565 values and the default indexed Sprite palette.
#define GFX_BLACK       0x0000
#define GFX_NAVY        0x000F
#define GFX_DARKGREEN   0x03E0
#define GFX_DARKCYAN    0x03EF
#define GFX_MAROON      0x7800
#define GFX_PURPLE      0x780F
#define GFX_OLIVE       0x7BE0
#define GFX_LIGHTGREY   0xD69A
#define GFX_DARKGREY    0x7BEF
#define GFX_BLUE        0x001F
#define GFX_GREEN       0x07E0
#define GFX_CYAN        0x07FF
#define GFX_RED         0xF800
#define GFX_MAGENTA     0xF81F
#define GFX_YELLOW      0xFFE0
#define GFX_WHITE       0xFFFF
#define GFX_ORANGE      0xFDA0
#define GFX_GREENYELLOW 0xB7E0
#define GFX_PINK        0xFE19
#define GFX_BROWN       0x9A60
#define GFX_GOLD        0xFEA0
#define GFX_SILVER      0xC618
#define GFX_SKYBLUE     0x867D
#define GFX_VIOLET      0x915C
#define GFX_TRANSPARENT 0x0120

static const uint16_t default_4bit_palette[] PROGMEM = {
  GFX_BLACK, GFX_BROWN, GFX_RED, GFX_ORANGE,
  GFX_YELLOW, GFX_GREEN, GFX_BLUE, GFX_PURPLE,
  GFX_DARKGREY, GFX_WHITE, GFX_CYAN, GFX_MAGENTA,
  GFX_MAROON, GFX_DARKGREEN, GFX_NAVY, GFX_PINK
};

// Snapshot of the current display and its constructor-selected transport.
// GPIOs use the same Arduino pin numbering as the constructor arguments.
struct DisplayInfo {
  const char *version = NICE_GFX_VERSION;
  uint32_t controllerId = 0;
  uint16_t nativeWidth = 0, nativeHeight = 0;
  uint16_t width = 0, height = 0;
  uint8_t rotation = 0;
  int resetPin = -1;
  bool initialized = false, asynchronous = false;
  nice_gfx::TransportInfo bus;
};

class NICE_GFX : public nice_gfx::PrintBase {
  friend class GFX_Sprite;
  friend struct nice_gfx::detail::DisplayAccess;

 public:

  NICE_GFX(const NICE_GFX &) = delete;
  NICE_GFX &operator=(const NICE_GFX &) = delete;
  virtual ~NICE_GFX();

  virtual nice_gfx::Status beginChecked();
  virtual nice_gfx::Status lastError() const { return _runtimeStatus; }
  nice_gfx::Status wait() { dmaWait(); return _runtimeStatus; }
  // Publishes buffered drawing once per logical update. E-paper returns after
  // accepting it; pollDisplay(nowMs) advances physical completion.
  nice_gfx::Status present() { return wait(); }
  bool asynchronous() const { return _panel && _panel->asynchronous(); }
  // Bind a physical BL input without driving it. Board presets supply their wiring at startup.
  nice_gfx::Status setBacklightPin(int pin, bool activeHigh = true);
#if NICE_GFX_NATIVE_IDF
  nice_gfx::Status configureBacklightPwm(int channel, int timer);
#endif
  // After begin(), switch the backlight or set its level (0..255). Off remembers the level.
  nice_gfx::Status setBacklight(bool enabled);
  nice_gfx::Status setBrightness(uint8_t level);
  // Transient attenuation relative to the user's saved brightness.
  nice_gfx::Status setBacklightScale(uint8_t scale);
  // Optional device controls report Unsupported on backends without the feature.
  // Call after View::finish(); an in-flight frame is never interrupted.
  nice_gfx::Status setPowerSave(bool enabled) {if(!_panel)return _runtimeStatus=nice_gfx::Status::NotInitialized;if(_panel->busy()||_panel->frameOpen())return _runtimeStatus=nice_gfx::Status::Busy;return _runtimeStatus=_panel->powerSave(enabled);}
  nice_gfx::Status setContrast(uint8_t value) {if(!_panel)return _runtimeStatus=nice_gfx::Status::NotInitialized;if(_panel->busy()||_panel->frameOpen())return _runtimeStatus=nice_gfx::Status::Busy;return _runtimeStatus=_panel->setContrast(value);}
  nice_gfx::DisplayCapabilities displayCapabilities() const {
    return _panel ? _panel->capabilities() : nice_gfx::DisplayCapabilities();
  }
  // Advances a buffered display's physical update without blocking input.
  nice_gfx::Status pollDisplay(uint32_t nowMs) { return _panel ? _panel->poll(nowMs) : nice_gfx::Status::NotInitialized; }
  bool displayRefreshing() const { return _panel && _panel->refreshBusy(); }
  // Absolute panel coordinates; stride and byte order are explicit, independent
  // of viewport/setSwapBytes. Keep data alive and unchanged until dmaWait().
  nice_gfx::Status flush(int32_t x, int32_t y, nice_gfx::PixelView view, bool async = true);

  // Initialize the display; beginChecked() additionally returns an error status.
  // Controller variants (including ST7735 tab) are PanelOptions at construction.
  void     begin();

  // Target sinks specialize physical output and in-memory storage.
  virtual void     drawPixel(int32_t x, int32_t y, uint32_t color),
                   fillRect(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t color);

  // Shared geometry dispatches spans to the target sink. Keeping algorithms
  // out of the vtable also lets small MCU builds discard unused primitives.
  void drawLine(int32_t xs, int32_t ys, int32_t xe, int32_t ye, uint32_t color);
  void drawFastVLine(int32_t x, int32_t y, int32_t h, uint32_t color);
  void drawFastHLine(int32_t x, int32_t y, int32_t w, uint32_t color);
  // 1bpp flash icon; transparent background, tint color, optional integer scale 1–8.
  void drawIcon(int32_t x, int32_t y, const nice_gfx::MonoIcon &icon, uint16_t color, uint8_t scale = 1);
  // An explicit background enables coverage blending on write-only panels.
  void drawIcon(int32_t x, int32_t y, const nice_gfx::MonoIcon &icon,
                uint16_t foreground, uint16_t background, uint8_t scale);
  // Applies to every font and icon. Disable for the original pixel silhouette.
  void setAntialiasing(bool enabled) { _antialiasing = enabled; }
  bool getAntialiasing() const { return _antialiasing; }

  int16_t drawChar(uint16_t uniCode, int32_t x, int32_t y);
  // Actual sink clip, including a physical tile independent of viewport changes.
  bool getRasterClip(int32_t &left,int32_t &top,int32_t &right,int32_t &bottom)const{return textRenderClip(left,top,right,bottom);}

  // Coverage glyphs share the normal clipped rasterizer and native memory fast path.
  // The caller owns immutable glyph storage for this synchronous call.
  void drawGlyph(const nice_gfx::TextGlyph &glyph,int32_t x,int32_t y,uint16_t width,uint16_t height,uint16_t color){renderTextGlyph(glyph,x,y,color,0,1,false,width,height);}

  virtual int16_t height(), width();
  virtual uint16_t readPixel(int32_t x, int32_t y);
  virtual void setWindow(int32_t left, int32_t top, int32_t right, int32_t bottom);
  virtual void pushColor(uint16_t color);
  virtual void begin_nin_write();
  virtual void end_nin_write();

  void setRotation(uint8_t rotation);
  uint8_t getRotation();
  void invertDisplay(bool enabled);

  // A relative viewport makes its requested corner the logical origin.
  // Rotation and viewport changes also replace any explicit origin.
  void setOrigin(int32_t x, int32_t y);
  int32_t getOriginX(), getOriginY();
  void setViewport(int32_t x, int32_t y, int32_t w, int32_t h, bool relative = true);
  bool checkViewport(int32_t x, int32_t y, int32_t w, int32_t h);
  int32_t getViewportX(), getViewportY(), getViewportWidth(), getViewportHeight();
  bool getViewportDatum();
  void frameViewport(uint16_t color, int32_t thickness);
  void resetViewport();

  // Window endpoints are inclusive. AddrWindow takes dimensions instead.
  bool clipWindow(int32_t *left, int32_t *top, int32_t *right, int32_t *bottom);
  bool clipAddrWindow(int32_t *x, int32_t *y, int32_t *w, int32_t *h);
  void setAddrWindow(int32_t x, int32_t y, int32_t w, int32_t h);
  void pushBlock(uint16_t color, uint32_t count);
  void pushPixels(const void *data, uint32_t count);

  void fillScreen(uint32_t color);
  void drawRect(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t color);
  void drawRoundRect(int32_t x, int32_t y, int32_t w, int32_t h, int32_t radius, uint32_t color);
  void fillRoundRect(int32_t x, int32_t y, int32_t w, int32_t h, int32_t radius, uint32_t color);
  void fillRectVGradient(int16_t x, int16_t y, int16_t w, int16_t h, uint32_t first, uint32_t last);
  void fillRectHGradient(int16_t x, int16_t y, int16_t w, int16_t h, uint32_t first, uint32_t last);
  void drawCircle(int32_t x, int32_t y, int32_t radius, uint32_t color);
  void fillCircle(int32_t x, int32_t y, int32_t radius, uint32_t color);
  void drawCircleHelper(int32_t x, int32_t y, int32_t radius, uint8_t corners, uint32_t color);
  void fillCircleHelper(int32_t x, int32_t y, int32_t radius, uint8_t halves, int32_t extra, uint32_t color);
  void drawEllipse(int16_t x, int16_t y, int32_t rx, int32_t ry, uint16_t color);
  void fillEllipse(int16_t x, int16_t y, int32_t rx, int32_t ry, uint16_t color);
  void drawTriangle(int32_t ax, int32_t ay, int32_t bx, int32_t by, int32_t cx, int32_t cy, uint32_t color);
  void fillTriangle(int32_t ax, int32_t ay, int32_t bx, int32_t by, int32_t cx, int32_t cy, uint32_t color);

  // The background sentinel samples the existing destination at each edge pixel.
  uint16_t drawPixel(int32_t x, int32_t y, uint32_t color, uint8_t alpha, uint32_t bg = 0x00FFFFFF);
  // Degrees increase clockwise from the bottom. Both radii are inclusive.
  // drawArc leaves radial ends sharp for adjacent segments.
  void drawArc(int32_t x, int32_t y, int32_t outer, int32_t inner, uint32_t from, uint32_t to,
               uint32_t fg, uint32_t bg, bool smooth = true);
  void drawSmoothArc(int32_t x, int32_t y, int32_t outer, int32_t inner, uint32_t from, uint32_t to,
                     uint32_t fg, uint32_t bg, bool roundEnds = false);
  void drawSmoothCircle(int32_t x, int32_t y, int32_t radius, uint32_t fg, uint32_t bg);
  void fillSmoothCircle(int32_t x, int32_t y, int32_t radius, uint32_t fg, uint32_t bg = 0x00FFFFFF);
  // Corner bits run clockwise from the upper left. A side joins two enabled corners.
  void drawSmoothRoundRect(int32_t x, int32_t y, int32_t outer, int32_t inner, int32_t w, int32_t h,
                           uint32_t fg, uint32_t bg = 0x00FFFFFF, uint8_t corners = 15);
  void fillSmoothRoundRect(int32_t x, int32_t y, int32_t w, int32_t h, int32_t radius,
                           uint32_t fg, uint32_t bg = 0x00FFFFFF);
  void drawSpot(float x, float y, float radius, uint32_t fg, uint32_t bg = 0x00FFFFFF);
  void drawWideLine(float ax, float ay, float bx, float by, float width, uint32_t fg, uint32_t bg = 0x00FFFFFF);
  void drawWedgeLine(float ax, float ay, float bx, float by, float radiusA, float radiusB,
                     uint32_t fg, uint32_t bg = 0x00FFFFFF);

  // Bitmap rows are byte-aligned. Bitmap reads high bits first, XBitmap reads low bits first.
  void drawBitmap(int16_t x, int16_t y, const uint8_t *data, int16_t w, int16_t h, uint16_t fg);
  void drawBitmap(int16_t x, int16_t y, const uint8_t *data, int16_t w, int16_t h, uint16_t fg, uint16_t bg);
  void drawXBitmap(int16_t x, int16_t y, const uint8_t *data, int16_t w, int16_t h, uint16_t fg);
  void drawXBitmap(int16_t x, int16_t y, const uint8_t *data, int16_t w, int16_t h, uint16_t fg, uint16_t bg);
  void setBitmapColor(uint16_t fg, uint16_t bg);
  void setPivot(int16_t x, int16_t y);
  int16_t getPivotX(), getPivotY();

  // readRect and pushRect exchange wire-order words. For pushImage and
  // pushPixels, setSwapBytes(true) selects native RGB565 words.
  void setSwapBytes(bool enabled);
  bool getSwapBytes();
  void readRect(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t *data);
  void pushRect(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t *data);
  void readRectRGB(int32_t x, int32_t y, int32_t w, int32_t h, uint8_t *rgb);
  void pushImage(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t *data);
  void pushImage(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t *data, uint16_t key);
  void pushImage(int32_t x, int32_t y, int32_t w, int32_t h, const uint16_t *data);
  void pushImage(int32_t x, int32_t y, int32_t w, int32_t h, const uint16_t *data, uint16_t key);
  void pushMaskedImage(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t *data, uint8_t *mask);
  // For packed images disable rgb332 and provide a palette for four-bit data.
  void pushImage(int32_t x, int32_t y, int32_t w, int32_t h, uint8_t *data,
                 bool rgb332 = true, uint16_t *palette = nullptr);
  void pushImage(int32_t x, int32_t y, int32_t w, int32_t h, uint8_t *data,
                 uint8_t key, bool rgb332 = true, uint16_t *palette = nullptr);
  void pushImage(int32_t x, int32_t y, int32_t w, int32_t h, const uint8_t *data,
                 bool rgb332, uint16_t *palette = nullptr);

  // Text uses the MonoFont selected by setFont(); all coordinates are pixels.
  int16_t drawNumber(long value, int32_t x, int32_t y);
  int16_t drawFloat(float value, uint8_t decimal, int32_t x, int32_t y);
  int16_t drawString(const char *string, int32_t x, int32_t y);
#if NICE_GFX_NATIVE_IDF
  int16_t drawString(const std::string &string, int32_t x, int32_t y);
#else
  int16_t drawString(const String &string, int32_t x, int32_t y);
#endif
  void setCursor(int16_t x, int16_t y);
  int16_t getCursorX(void), getCursorY(void);
  void setTextColor(uint16_t color);
  void setTextColor(uint16_t foreground, uint16_t background);
  void setTextSize(uint8_t size);
  void setTextWrap(bool wrapX, bool wrapY = false);
  void setTextDatum(uint8_t datum);
  uint8_t getTextDatum(void);
  void setTextPadding(uint16_t width);
  uint16_t getTextPadding(void);
  // No font is implicit. nullptr clears the selection and disables text drawing.
  void setFont(const nice_gfx::MonoFont *font);
  // Register a static-lifetime provider at startup, before drawing on any target.
  static void setInlineGlyphProvider(const nice_gfx::InlineGlyphProvider *provider);
  void setFont(const nice_gfx::MonoFont &font) { setFont(&font); }
  const nice_gfx::MonoFont *getFont() const { return _monoFont; }
  int16_t textWidth(const char *string);
#if NICE_GFX_NATIVE_IDF
  int16_t textWidth(const std::string &string);
#else
  int16_t textWidth(const String &string);
#endif
  int16_t fontHeight(void);
  uint16_t decodeUTF8(uint8_t *buf, uint16_t *index, uint16_t remaining);
  uint16_t decodeUTF8(uint8_t c);
  using nice_gfx::PrintBase::write;
  size_t write(uint8_t) override;

  // Controller commands, including big-endian multi-byte register reads.
  void writecommand(uint16_t command);
  void writecommand(uint16_t command, const uint8_t *data, uint32_t size);
  void writeRegister8(uint16_t address, uint8_t value);
  void writeRegister16(uint16_t address, uint16_t value);
  void writedata(uint8_t value);
  void commandList(const uint8_t *program);
  uint8_t readcommand8(uint16_t command, uint8_t index = 0);
  uint16_t readcommand16(uint16_t command, uint8_t index = 0);
  uint32_t readcommand32(uint16_t command, uint8_t index = 0);

  uint16_t color565(uint8_t red, uint8_t green, uint8_t blue);
  uint16_t color8to16(uint8_t rgb332);
  uint8_t color16to8(uint16_t rgb565);
  uint32_t color16to24(uint16_t rgb565);
  uint32_t color24to16(uint32_t rgb888);
  uint16_t alphaBlend(uint8_t opacity, uint16_t fg, uint16_t bg);
  uint16_t alphaBlend(uint8_t opacity, uint16_t fg, uint16_t bg, uint8_t dither);
  uint32_t alphaBlend24(uint8_t opacity, uint32_t fg, uint32_t bg, uint8_t dither = 0);

  // DMA capability belongs to the selected transport. Sources remain immutable
  // and must remain alive and unchanged until dmaWait() or endWrite().
  bool initDMA();
  void deInitDMA();
  // Clipping preserves source stride. Optional buffer receives the clipped copy.
  void pushImageDMA(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t *data, uint16_t *buffer = nullptr);
  void pushImageDMA(int32_t x, int32_t y, int32_t w, int32_t h, const uint16_t *data);
  void pushPixelsDMA(uint16_t *image, uint32_t count);
  bool dmaBusy();
  void dmaWait();
  bool DMA_Enabled = false;
  void startWrite();
  void endWrite();

  void setAttribute(uint8_t id = 0, uint8_t value = 0);
  uint8_t getAttribute(uint8_t id = 0);

  // Controller, dimensions, GPIOs and transport capabilities of this object.
  DisplayInfo displayInfo() const;
  // RGB pixel clock change; other transports return Unsupported.
  nice_gfx::Status setPixelClockHz(uint32_t hz);

  // Public sketch state. For packed bitmap sources bit 1 selects bitmap_fg.
  uint32_t textcolor, textbgcolor, bitmap_fg, bitmap_bg;
  uint8_t textsize, textdatum, rotation;
  uint8_t decoderState = 0;
  uint32_t decoderBuffer = 0;

 private:
  const nice_gfx::MonoFont *_monoFont = nullptr;
  int16_t inlineGlyphId(uint32_t code) const;
  int16_t textAdvance(uint32_t code, int16_t id) const;
  int16_t drawTextScalar(uint32_t code, int16_t id, int32_t x, int32_t y);
  bool _antialiasing = true;

  nice_gfx::Backend *_panel = nullptr; // Internal reference; the concrete display owns its backend and transport.
#if defined(CONFIG_IDF_TARGET_ESP32S31)
  nice_gfx::detail::S31FlashImageCache flashImageCache_;
#endif
  nice_gfx::Status _runtimeStatus = nice_gfx::Status::NotInitialized;
  uint8_t _brightness = 255;
  bool _backlightEnabled = true;
  nice_gfx::TouchController *_touch = nullptr;
  inline void beginPanelWrite();
  inline void endPanelWrite();
  void appendPixel(uint16_t color);
  void submitRgb(int32_t x, int32_t y, int32_t w, int32_t h, const uint16_t *pixels,
                 bool native, bool flash, int32_t key = -1, const uint8_t *mask = nullptr);
  void submitIndexed(int32_t x, int32_t y, int32_t w, int32_t h, const uint8_t *indices,
                     bool rgb332, const uint16_t *palette, bool flash, int key = -1);

  bool     locked, inTransaction;
  uint32_t _writeDepth = 0; // Explicit user batches can nest with Sprite transfers.

 protected:
  nice_gfx::detail::BacklightOutput _backlight;
  virtual bool backlightReady() const { return _panel && _panel->ready(); }
  // Nesting preserves an enclosing draw operation or the application's batch.
  // A scope also closes on early return, so clipping cannot leave a batch open.
  class WriteScope {
   public:
    explicit WriteScope(NICE_GFX &target) : target_(target), previous_(target.inTransaction) {
      target_.begin_nin_write();
      target_.inTransaction = true;
    }
    ~WriteScope() {
      target_.inTransaction = previous_;
      target_.end_nin_write();
    }
   private:
    NICE_GFX &target_;
    bool previous_;
    WriteScope(const WriteScope &) = delete;
    WriteScope &operator=(const WriteScope &) = delete;
  };
  explicit NICE_GFX(nice_gfx::Backend &panel); // Internal facade binding only.
  nice_gfx::Status selectBackend(nice_gfx::Backend &panel);
  NICE_GFX(int16_t width, int16_t height); // Offscreen renderer, used by Sprite.

  // Font decoding is shared; virtual fillRect supplies the memory span target.
  // Packed Sprite colors are indices/bits instead of RGB565 blend colors.
  virtual bool supportsTextCoverage() const { return true; }
  // Absolute output bounds may be smaller than a caller's logical viewport.
  // Tile targets expose their borrowed region before font samples are decoded.
  virtual bool textRenderClip(int32_t &left,int32_t &top,int32_t &right,int32_t &bottom) const {
    left=_vpX;top=_vpY;right=_vpW;bottom=_vpH;
    return !_vpOoB && right>left && bottom>top;
  }
  // Absolute rectangles have already been clipped by the shared glyph
  // renderer. Memory targets can consume a span without repeating viewport
  // clipping or dispatching readPixel/drawPixel for every coverage sample.
  // Coverage 15 stores color; lower coverage blends against each destination.
  // Returning false retains the ordinary display/Sprite fallback, including
  // readback errors and write-only display handling.
  virtual bool textRenderSpan(int32_t, int32_t, int32_t, int32_t, uint16_t, uint8_t) {
    return false;
  }
  // Coverage4 leaves may be consumed once by a memory backend. Bounds are
  // absolute; clip coordinates address the final raster dimensions. A false
  // result leaves all pixels untouched and retains the shared run renderer.
  virtual bool textRenderGrayGlyph(const nice_gfx::TextGlyph &,uint16_t,uint16_t,int64_t,int64_t,
      const nice_gfx::TextRasterClip &,uint16_t,uint16_t,bool) { return false; }
  void renderTextGlyph(const nice_gfx::TextGlyph &glyph, int32_t x, int32_t y,
      uint32_t foreground, uint32_t background, uint8_t scale, bool opaque,
      uint16_t targetWidth = 0, uint16_t targetHeight = 0);

  int32_t _init_width, _init_height;
  int32_t _width, _height;
  int16_t _xPivot, _yPivot;

  // Absolute clip [X,W) x [Y,H), followed by the logical drawing origin
  // and the dimensions requested by the caller before clipping.
  int32_t _vpX, _vpY, _vpW, _vpH;
  int32_t _xDatum, _yDatum, _xWidth, _yHeight;
  bool _vpDatum, _vpOoB;
  int32_t cursor_x, cursor_y, padX;
  bool textwrapX, textwrapY, _swapBytes, _utf8, _psram_enable;

 public:
  void attachTouch(nice_gfx::TouchController &touch) { _touch = &touch; }
  uint8_t getTouchRaw(uint16_t *x, uint16_t *y);
  uint16_t getTouchRawZ();
  uint8_t getTouch(uint16_t *x, uint16_t *y, uint16_t threshold = 600);
  void convertRawXY(uint16_t *x, uint16_t *y);
  void setTouch(const uint16_t *data);
  void calibrateTouch(uint16_t *data, uint32_t foreground, uint32_t background, uint8_t size);
  nice_gfx::Status calibrateTouchChecked(uint16_t *data, uint32_t foreground,
      uint32_t background, uint8_t size = 8, uint32_t timeoutMs = 30000);

}; // End of class NICE_GFX

inline nice_gfx::Backend *nice_gfx::detail::DisplayAccess::panel(NICE_GFX &display) {
  return display._panel;
}

// Kept for sketches using the original public helpers.
template<class T> static inline void transpose(T &left, T &right) {
  T previous(left);
  left = right;
  right = previous;
}

// Interpolate two RGB565 lanes together. The 6-bit weight keeps the blue
// product below bit 11, so it cannot carry into the red product.
template<class A, class F, class B>
static inline uint16_t fastBlend(A alpha, F foreground, B background) {
  const uint32_t weight = uint8_t(alpha);
  const uint32_t coarse = weight / 4;
  const uint32_t rb = (foreground & 0xf81fu) * coarse + (background & 0xf81fu) * (64 - coarse);
  const uint32_t g = (foreground & 0x07e0u) * weight + (background & 0x07e0u) * (256 - weight);
  return uint16_t(((rb >> 6) & 0xf81fu) | ((g >> 8) & 0x07e0u));
}

#endif
