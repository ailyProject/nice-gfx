// Included in View.cpp after View::Impl is complete.
namespace {

bool samePaletteText(const char *first, const char *second) {
  return first == second || (first && second && strcmp(first, second) == 0);
}

bool samePaletteLayout(const ProjectDesc &base, const ProjectDesc &variant) {
  if (variant.version != ResourceVersion || !variant.pages || variant.count != base.count || variant.initial != base.initial) return false;
  for (uint16_t pageIndex = 0; pageIndex < base.count; ++pageIndex) {
    const auto &before = base.pages[pageIndex];
    const auto &after = variant.pages[pageIndex];
    if (!after.nodes || !samePaletteText(before.path, after.path) || before.count != after.count ||
        before.width != after.width || before.height != after.height) return false;
    for (uint16_t index = 0; index < before.count; ++index) {
      const auto &a = before.nodes[index];
      const auto &b = after.nodes[index];
      if (a.id != b.id || a.parent != b.parent || a.kind != b.kind || a.flags != b.flags ||
          a.rect.x != b.rect.x || a.rect.y != b.rect.y || a.rect.width != b.rect.width || a.rect.height != b.rect.height ||
          a.targetId != b.targetId || a.routeAction != b.routeAction || !samePaletteText(a.route, b.route) ||
          !samePaletteText(a.text, b.text) || a.minimum != b.minimum || a.maximum != b.maximum || a.step != b.step ||
          a.value != b.value) return false;
      if (bool(a.media) != bool(b.media) || (a.media && a.media != b.media &&
          (a.media->width != b.media->width || a.media->height != b.media->height || a.media->frames != b.media->frames ||
           a.media->fps != b.media->fps || a.media->bytesPerPixel != b.media->bytesPerPixel || !validMedia(*b.media)))) return false;
    }
  }
  return true;
}

} // namespace

bool View::applyProjectPalette(const ProjectDesc &variant, PaletteSetup setup) {
  auto &s = *impl_;
  if (!s.resourceSource) return false;
  if (s.pendingPalette == &variant) return true;
  if (s.resourceSource == &variant) {
    s.pendingPalette = nullptr;
    s.pendingPaletteSetup = nullptr;
    return true;
  }
  if (!samePaletteLayout(*s.resourceSource, variant)) return false;
  s.pendingPalette = &variant;
  s.pendingPaletteSetup = setup;
  applyPendingProjectPalette();
  return true;
}

const ProjectDesc *View::selectedProjectPalette() const {
  const auto &s = *impl_;
  return s.pendingPalette ? s.pendingPalette : s.resourceSource;
}

void View::applyPaletteInput(const InputConfig &config) {
  auto &s = *impl_;
  s.input = &config;
  s.refresh->invalidateAll();
}

void View::applyPendingProjectPalette() {
  auto &s = *impl_;
  if (!s.pendingPalette || s.processing || s.down || s.keyboardPointer || s.systemChromeDragging ||
      s.refresh->busy() || s.pendingNavigation || s.transition.active ||
      s.backAnimation.active || s.groupMotion.active || s.updateDepth) return;
#if NICE_GFX_P4_NATIVE_PRESENTATION_PIPELINE
  if (!s.nativePipelineConfigurationReady()) return;
#endif
  const ProjectDesc &variant = *s.pendingPalette;
  const auto setup = s.pendingPaletteSetup;
  s.pendingPalette = nullptr;
  s.pendingPaletteSetup = nullptr;
  s.releaseSnapshot();
  s.releaseColdFadeSurface();
  for (uint16_t index = 0; index < s.project->count; ++index) s.clearSurfacePage(&s.project->pages[index]);
#if NICE_GFX_UI_RETAINED_PAGER
  s.pagerCache.page = nullptr;
  s.pagerCache.ready = 0;
  s.pagerCache.inspected = false;
#endif
  ++s.surfaceMutationEpoch;
  s.clearFrameGeometryMemo();
  s.frameSourceOwner = nextFrameSourceOwner();
  s.jpegPaintLease.reset();
  s.jpegPrefetch.cancel();
  s.resourceSource = &variant;
  s.project = &variant;
  if (s.preparedLayoutPages) {
    for (uint16_t i = 0; i < variant.count; ++i) s.preparedLayoutPages[i] = variant.pages[i];
  }
  if (s.resourcePages) {
    for (auto &slot : s.resourceSlots) slot.page = NoParent;
    for (uint16_t index = 0; index < variant.count; ++index) {
      s.resourcePages[index] = variant.pages[index];
      if (s.layoutVariant) {
        s.resourcePages[index].width = s.layoutVariant->width;
        s.resourcePages[index].height = s.layoutVariant->height;
      }
    }
    s.resourceProject = variant;
    s.resourceProject.pages = s.resourcePages.get();
    s.project = &s.resourceProject;
    s.cacheResourcePage(s.history.back());
  }
  s.compiledStyleCount = 0;
  for (auto &page : s.pages) for (auto &node : page) node.styleIndex = NoParent;
  s.lookupPage = s.componentsPage = s.tickPage = nullptr;
  if (setup) setup(*this);
  s.refresh->invalidateAll();
}
