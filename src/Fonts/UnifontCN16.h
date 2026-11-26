#pragma once
#include "Monospace.h"
namespace nice_gfx { namespace fonts {
// The full font exceeds AVR's near-PROGMEM limits. Use a generated subset there.
#if !defined(__AVR__)
#if defined(NICE_GFX_S31_PACKED_UNIFONT) && NICE_GFX_S31_PACKED_UNIFONT
extern MonoFont UnifontCN16;
// Call once on the UI owner after PSRAM is ready and before mounting the view.
bool prepareUnifontCN16();
#else
extern const MonoFont UnifontCN16;
inline bool prepareUnifontCN16() { return true; }
#endif
#endif
} }
