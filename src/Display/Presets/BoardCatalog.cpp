#include "BoardCatalog.h"
#include <string.h>

namespace nice_gfx {
namespace {
constexpr BoardPresetInfo describe(BoardDefaults board, BoardSupport support, const char *id,
    const char *label, const char *displayClass, const char *fqbn, const char *display,
    bool generic, const char *pinLabels, const char *controller, const char *notes) {
  return {id, label, displayClass, fqbn, display, support, generic, board.width, board.height,
          board.rotation, board.frequency, board.pins, pinLabels,
          {controller, board.touch.sda, board.touch.scl, board.touch.reset, board.touch.irq,
           board.touch.address}, notes};
}
} // namespace

// Keep each record's characters in its own object. Some embedded linkers keep a
// whole translation unit's string literals when a single preset() is referenced.
#define NICE_GFX_BOARD_DESCRIPTION(name, idText, labelText, classText, fqbnText, profileText, \
                                   generic, pinsText, touchText, notesText)                   \
  const BoardPresetInfo &BoardPresetTraits<BoardPresetId::name>::info() {                     \
    static constexpr struct {                                                               \
      char id[sizeof(idText)], label[sizeof(labelText)], displayClass[sizeof(classText)];    \
      char fqbn[sizeof(fqbnText)], profile[sizeof(profileText)], pins[sizeof(pinsText)];     \
      char controller[sizeof(touchText)], notes[sizeof(notesText)];                          \
    } text = {idText, labelText, classText, fqbnText, profileText, pinsText, touchText, notesText}; \
    static constexpr BoardPresetInfo value = describe(defaults(), support, text.id, text.label,  \
        text.displayClass, text.fqbn, text.profile, generic, text.pins, text.controller, text.notes); \
    return value;                                                                            \
  }
#include "detail/BoardDescriptions.inc"
#undef NICE_GFX_BOARD_DESCRIPTION

const BoardPresetInfo *boardPresetAt(size_t index) {
  switch (index) {
#define NICE_GFX_BOARD(name, slot, ...) case slot: return &BoardPresetTraits<BoardPresetId::name>::info();
#include "detail/BoardEntries.inc"
#undef NICE_GFX_BOARD
    default: return nullptr;
  }
}

const BoardPresetInfo *findBoardPreset(const char *id) {
  if (!id) return nullptr;
  for (size_t index = 0; index < BoardPresetCount; ++index) {
    const auto *entry = boardPresetAt(index);
    if (strcmp(entry->id, id) == 0) return entry;
  }
  return nullptr;
}
} // namespace nice_gfx
