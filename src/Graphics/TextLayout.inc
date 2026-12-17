#include "../Core/Utf8.h"
#include "../Fonts/Text.h"

namespace {
const nice_gfx::InlineGlyphProvider *inlineGlyphProvider = nullptr;

// Logical viewports may be wider than the public 16-bit size API.
int16_t displayExtent(int32_t pixels) {
  return int16_t(std::min<int32_t>(pixels, INT16_MAX));
}
}

int16_t NICE_GFX::width()  { return displayExtent(_vpDatum ? _xWidth : _width); }
int16_t NICE_GFX::height() { return displayExtent(_vpDatum ? _yHeight : _height); }

void NICE_GFX::setPivot(int16_t x, int16_t y) {
  _xPivot = x;
  _yPivot = y;
}

int16_t NICE_GFX::getPivotX() { return _xPivot; }
int16_t NICE_GFX::getPivotY() { return _yPivot; }

void NICE_GFX::setCursor(int16_t x, int16_t y) {
  cursor_x = x;
  cursor_y = y;
}

int16_t NICE_GFX::getCursorX() { return int16_t(cursor_x); }
int16_t NICE_GFX::getCursorY() { return int16_t(cursor_y); }

void NICE_GFX::setTextDatum(uint8_t datum) { textdatum = datum; }
uint8_t NICE_GFX::getTextDatum() { return textdatum; }
void NICE_GFX::setTextPadding(uint16_t pixels) { padX = pixels; }
uint16_t NICE_GFX::getTextPadding() { return uint16_t(padX); }

void NICE_GFX::setTextWrap(bool horizontal, bool vertical) {
  textwrapX = horizontal;
  textwrapY = vertical;
}

void NICE_GFX::setTextSize(uint8_t scale) {
  textsize = std::max<uint8_t>(1, std::min<uint8_t>(scale, 7));
}

void NICE_GFX::setTextColor(uint16_t ink) {
  setTextColor(ink, ink);  // Equal colors select transparent glyph rendering.
}

void NICE_GFX::setTextColor(uint16_t ink, uint16_t paper) {
  textcolor = ink;
  textbgcolor = paper;
}

void NICE_GFX::setBitmapColor(uint16_t ink, uint16_t paper) {
  bitmap_fg = ink;
  bitmap_bg = ink == paper ? uint16_t(ink ^ 0xFFFFu) : paper;
}

void NICE_GFX::setInlineGlyphProvider(const nice_gfx::InlineGlyphProvider *provider) {
  inlineGlyphProvider = provider;
}

int16_t NICE_GFX::inlineGlyphId(uint32_t code) const {
  if (code < 128 || !inlineGlyphProvider) return 0;
  return inlineGlyphProvider->lookup(code);
}

int16_t NICE_GFX::fontHeight() {
  return _monoFont ? int16_t(_monoFont->height * textsize) : 0;
}

int16_t NICE_GFX::textAdvance(uint32_t code, int16_t id) const {
  if (!_monoFont || id < 0) return 0;
  if (id > 0) return int16_t(_monoFont->height * textsize);  // Inline icons occupy one square cell.
  const auto glyph = nice_gfx::bmpOrReplacement(code);
  return int16_t(nice_gfx::detail::monoAdvance(*_monoFont, glyph) * textsize);
}

#if NICE_GFX_NATIVE_IDF
int16_t NICE_GFX::textWidth(const std::string &text)
#else
int16_t NICE_GFX::textWidth(const String &text)
#endif
{
  return textWidth(text.c_str());
}

int16_t NICE_GFX::textWidth(const char *text) {
  if (!_monoFont || !text) return 0;
  // Measuring a string must leave a partially received print() scalar intact.
  int32_t pixels = 0;
  while (*text) {
    const auto scalar = nice_gfx::nextTextScalar(text, _utf8);
    pixels += textAdvance(scalar, inlineGlyphId(scalar));
    if (pixels >= INT16_MAX) return INT16_MAX;
  }
  return int16_t(pixels);
}
