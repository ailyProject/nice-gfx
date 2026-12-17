// One backend transaction can contain nested drawing scopes. Only its
// outermost owner finishes queued work and publishes the completion status.
inline void NICE_GFX::beginPanelWrite() {
  if (!locked) return;
  locked = false;
  if (!_panel || !_panel->ready()) {
    _runtimeStatus = nice_gfx::Status::NotInitialized;
    return;
  }
  _runtimeStatus = _panel->beginWrite();
}

inline void NICE_GFX::endPanelWrite() {
  if (locked || inTransaction) return;
  dmaWait();
  locked = true;
}

void NICE_GFX::begin_nin_write() { beginPanelWrite(); }
void NICE_GFX::end_nin_write() { endPanelWrite(); }
