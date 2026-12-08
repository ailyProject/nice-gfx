#include "../GfxMonoLatin16.h"
#include "../FontStorage.h"

namespace nice_gfx { namespace fonts {
#if defined(__AVR__)
#include "GfxMonoLatin16-mono.inc"
#else
#include "GfxMonoLatin16-gray.inc"
#endif
} }
