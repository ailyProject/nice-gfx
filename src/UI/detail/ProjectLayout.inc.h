// Included after the View implementation and its resource compatibility checks.
Status View::prepareLayout(const LayoutVariantDesc *variant) {
  auto &s = *impl_;
  if (!s.resourceSource) return Status::NotInitialized;
  if (!s.layoutIdle()) return Status::Busy;
  s.layoutPrepared = false;
  const auto &source = *s.resourceSource;
  if (variant && (s.validatedLayout != variant || s.validatedLayoutSource != &source)) {
    if (!variant->base || !variant->pages || variant->count != source.count ||
        (variant->base != &source && !samePaletteLayout(source, *variant->base))) return Status::InvalidArgument;
    const auto &base = source.pages[0];
    // The scanout, retained surface pool and its slots keep their existing size.
    if (variant->width != base.height || variant->height != base.width) return Status::InvalidArgument;
    for (uint16_t p = 0; p < source.count; ++p) {
      const auto &page = source.pages[p];
      const auto &layout = variant->pages[p];
      if (!layout.rects || layout.count != page.count) return Status::InvalidArgument;
      for (uint16_t i = 0; i < page.count; ++i) {
        const Rect box = layout.rects[i].expanded();
        const auto &node = page.nodes[i];
        if (!detail::validNodeRect(box) || !validGradient(node.style.gradient, box) ||
            (node.kind == Kind::Pager && !detail::pagerFits(page, i, box))) return Status::InvalidArgument;
      }
    }
    if (!s.resourcePages && !s.preparedLayoutPages) {
      // Only PageDesc is materialized. Node/style/geometry tables remain in flash.
      const size_t bytes = size_t(source.count) * sizeof(PageDesc);
      auto *rows = static_cast<PageDesc *>(platform::allocateUiMetadata(bytes, 0));
      if (!rows) return Status::NoMemory;
      for (uint16_t i = 0; i < source.count; ++i) new(rows + i) PageDesc(source.pages[i]);
      s.preparedLayoutPages.reset(rows);
    }
    s.validatedLayout = variant;
    s.validatedLayoutSource = &source;
  }
  s.preparedLayout = variant;
  s.layoutPrepared = true;
  return Status::Ok;
}

Status View::applyLayout(const LayoutVariantDesc *variant) {
  auto &s = *impl_;
  if (!s.resourceSource) return Status::NotInitialized;
  if (!s.layoutPrepared || s.preparedLayout != variant) return Status::InvalidArgument;
  if (!s.layoutIdle()) return Status::Busy;
  const auto &source = *s.resourceSource;
  const uint16_t width = variant ? variant->width : source.pages[0].width;
  const uint16_t height = variant ? variant->height : source.pages[0].height;
  if (s.display.width() != width || s.display.height() != height) return Status::InvalidArgument;
  // The scheduler borrows the backend. A board can replace it while the
  // NICE_GFX facade itself remains at its original address.
  if (!s.refresh->rebindDisplay(s.display)) return Status::NotInitialized;
  s.layoutPrepared = false;

  s.releaseSnapshot();
  s.releaseColdFadeSurface();
  s.clearSystemModalPanelColdFeedback();
  for (uint16_t i = 0; i < source.count; ++i) s.clearSurfacePage(&s.project->pages[i]);
#if NICE_GFX_UI_NATIVE_CACHE_REPAIR && NICE_GFX_UI_NATIVE_PREFIX_CACHE && NICE_GFX_UI_ROI_PREFIX_BOOTSTRAP
  s.clearNativeRoiPrefixes();
#endif
#if NICE_GFX_UI_RETAINED_PAGER
  s.pagerCache.page = nullptr;
  s.pagerCache.ready = 0;
  s.pagerCache.inspected = false;
#endif
  s.releaseHomeOverlayWorkingBuffers();
  s.homeUnderlay.prefixNodes.clear();
  s.clearFrameGeometryMemo();
  s.frameSourceOwner = nextFrameSourceOwner();
#if NICE_GFX_UI_RETAINED_CHART_INK
  s.retainedOwner = nextRetainedChartOwner();
  for (auto &buffer : s.retainedBuffers) buffer = {};
#endif
  s.displayPolicy = DisplayPolicy::from(s.display.displayCapabilities());
  if (!s.surfaces.empty()) s.cacheOrder = s.surfacePixelOrder(width, s.compressedCapacity);
  ++s.surfaceMutationEpoch;
  s.verticalScroll = {};
  s.animation.active = s.inertia.active = false;
  s.lookupPage = s.componentsPage = s.tickPage = s.subtreeRangePage = nullptr;
  if (!s.resourcePages && s.preparedLayoutPages) {
    for (auto &tween : s.mediaTweens) {
      tween.page = s.preparedLayoutPages.get() + (tween.page - s.project->pages);
    }
    s.resourcePages = std::move(s.preparedLayoutPages);
    s.resourcePageCount = source.count;
    s.resourceProject = source;
    s.resourceProject.pages = s.resourcePages.get();
    s.project = &s.resourceProject;
  }
  s.layoutVariant = variant;
  for (uint16_t p = 0; p < source.count; ++p) {
    if (s.resourcePages) {
      s.resourcePages[p].width = width;
      s.resourcePages[p].height = height;
    }
    const auto &page = s.project->pages[p];
    auto &values = s.pages[p];
    for (size_t i = 0; i < values.size(); ++i) {
      auto &node = values[i];
      if (!scrolling(node.kind)) continue;
      int32_t maxX, maxY;
      s.extent(page, values, int(i), maxX, maxY);
      if (node.kind == Kind::Pager) {
        const auto box = contentBox(s.layoutRect(page, values, int(i)), s.styleFor(page, values, int(i)));
        node.scrollX = clamp32(node.value * box.width, 0, maxX);
      } else node.scrollX = clamp32(node.scrollX, 0, maxX);
      node.scrollY = clamp32(node.scrollY, 0, maxY);
    }
  }
  // An opened sheet retains its reveal/animation clock across a turn. Rebase its
  // dim/clip rectangle from the new layout without counting its own spring offset twice.
  if (!s.history.empty()) for (auto &behavior : s.behaviors) {
    if (!behavior.open || behavior.page != s.history.back() || !s.behaviorPanel(behavior)) continue;
    const int node = s.find(behavior.desc.id);
    if (node < 0) continue;
    behavior.full = s.rect(node);
    if (behavior.desc.motion == DialogMotion::Spring) behavior.full.y -= s.state()[node].animationY;
    s.updateBehaviorVisual(behavior);
  }
  ++s.inputLayoutEpoch;
  if (s.softInput.visible) s.buildKeyboard(s.softInput);
  return Status::Ok;
}
