// The preceding frame is a valid scroll source only when the viewport
// contains translated descendants over a uniform, stationary backdrop.
struct PendingVerticalScroll {
  const PageDesc *page = nullptr;
  int node = -1;
  int32_t fromY = 0;
  uint32_t damage = 0;
  Rect raster{};
} verticalScroll;

void noteVerticalScroll(int node, int32_t fromY, bool vertical) {
  const auto *panel = nice_gfx::detail::DisplayAccess::panel(display);
  if (!NICE_GFX_UI_BACKEND_FRAME_COMPOSITION || !vertical || !panel || !panel->supportsFrameBlit() || !panel->supportsVerticalScrollComposition() ||
      transition.active || groupMotion.active || backPrepared || backAnimation.active ||
      displayPolicy.monochrome || displayPolicy.slowRefresh || renderBudget.maxPixelsPerTick ||
      softInput.visible || keyInput || focusStyleCount || circularKeyboard ||
      menuMotionConfigured || !behaviorVisuals.empty() || systemChromeDragging) {
    verticalScroll = {};
    return;
  }
  const uint32_t damage=refresh->damageRevision();
  const bool same=verticalScroll.page==&page() && verticalScroll.node==node && verticalScroll.damage==damage;
  if (!refresh->dirty()) {
    Rect raster;
    if (same) raster=verticalScroll.raster;
    else if (!verticalScrollViewport(page(),state(),node,*panel,raster)) {
      verticalScroll={};
      return;
    }
    verticalScroll = {&page(), node, fromY, damage, raster};
  } else if (!same) {
    verticalScroll = {};
  }
}

bool verticalScrollViewport(const PageDesc &p, const RetainedVector<State> &values,
                            int index, const Backend &panel, Rect &raster) {
  constexpr uint16_t clear = Transparent | ActiveTransparent | DisabledTransparent;
  if (index <= 0 || values[index].parent != 0 || !visible(p, values, index) ||
      values[index].kind != Kind::Scroll || (values[index].flags & (Horizontal | Disabled)) ||
      p.nodes[index].pager.indicatorHeight ||
      (values[index].flags & clear) != clear || !prepareSubtreeRanges() ||
      subtreeEnds[index] == NoParent) return false;
  const auto &root = styleFor(p, values, 0);
  const auto &scroll = styleFor(p, values, index);
  const Rect bounds = poseRect(p, values, index);
  const Rect viewport = intersect(childBox(p, values, index, bounds), clip(p, values, index));
  const Rect background = poseRect(p, values, 0);
  if (values[0].kind != Kind::Container || values[0].flags & (clear | Disabled) ||
      background.x || background.y || background.width != p.width || background.height != p.height ||
      root.gradient || root.radius || root.borderWidth ||
      scroll.gradient || scroll.radius || scroll.borderWidth || viewport.width <= 0 || viewport.height <= 0 ||
      viewport.x != bounds.x || viewport.y != bounds.y ||
      viewport.width != bounds.width || viewport.height != bounds.height) return false;

  int32_t left=viewport.x+viewport.width,right=viewport.x;
  for (uint16_t node = 0; node < p.count; ++node) {
    if (!visible(p, values, node)) continue;
    const auto &desc = p.nodes[node];
    const auto &value = values[node];
    const bool translated = node >= index && node < subtreeEnds[index];
    if (node && !translated) {
      const Rect ink = intersect(poseRect(p, values, node), clip(p, values, node));
      const Rect overlap = intersect(ink, viewport);
      if (overlap.width > 0 && overlap.height > 0) return false;
      continue;
    }
    if (desc.kind != value.kind || desc.parent != value.parent || desc.motion ||
        value.animating || value.animationPending || value.opacity != 255 ||
        desc.instrument || value.instrument || viewportOverlayRoot(p, node) || componentFor(node)) return false;
    if (node == index) continue;
    switch (value.kind) {
      case Kind::Container:
      case Kind::Text:
      case Kind::Label:
      case Kind::Icon:
      case Kind::Button:
      case Kind::Switch:
        break;
      case Kind::Media:
        if (value.imageOverride || !desc.media || desc.media->frames != 1) return false;
        break;
      default:
        return false;
    }
    if (!node) continue;
    // All these painters are clipped to their posed rectangles. Ignore Y:
    // an offscreen row can still enter from either edge during the scroll.
    const Rect ink=poseRect(p,values,node);
    if (ink.width>0 && ink.height>0) {
      left=std::min(left,std::max(ink.x,viewport.x));
      right=std::max(right,std::min(ink.x+ink.width,viewport.x+viewport.width));
    }
  }
  const int32_t align=panel.windowAlignmentX();
  if (right<=left || !align) return false;
  left-=left%align;
  right=(right+align-1)/align*align;
  if (left<viewport.x || right>viewport.x+viewport.width) return false;
  raster={left,viewport.y,right-left,viewport.height};
  return true;
}

bool invalidateVerticalScroll() {
  if (!verticalScroll.page) return false;
  surfaceWarmPending=!surfaces.empty();
  ++surfaceMutationEpoch;
  invalidatePageRect(verticalScroll.raster);
  verticalScroll.damage=refresh->damageRevision();
  return true;
}

static Status renderVerticalScrollStrip(void *context, const DirtyRect &area,
                                       uint16_t *pixels, size_t stride) {
  auto &self = *static_cast<Impl *>(context);
  const auto previousOrder = self.renderOrder;
  self.renderOrder = PixelOrder::Native;
  const Status status = render(context, area, pixels, stride);
  self.renderOrder = previousOrder;
  return status;
}

Status composeVerticalScroll(Backend &panel, bool &geometryPrepared) {
  const auto &pending = verticalScroll;
  if (!pending.page || !panel.supportsFrameBlit() || !panel.supportsVerticalScrollComposition() ||
      pending.page != rasterFrame.current.page || pending.damage != refresh->damageRevision() ||
      refresh->pendingRegions() != 1 || snapshotTransition || rasterFrame.preview.page ||
      snapshotSurface || snapshotAnimationSurface || snapshotPressed >= 0 ||
      snapshotKeyboard.visible || snapshotInput || focusStyleCount || circularKeyboard ||
      menuMotionConfigured || !behaviorVisuals.empty() || systemChromeDragging ||
      (snapshotGroupIndex >= 0 && snapshotGroup.indicatorHeight) || snapshotMarqueeId) return Status::Unsupported;

  const auto &p = *rasterFrame.current.page;
  const auto &values = rasterFrame.current.values;
  const Rect &viewport=pending.raster;
  DirtyRect damage;
  if (!refresh->pendingRegion(0, damage) || damage.x != viewport.x || damage.y != viewport.y ||
      damage.width != viewport.width || damage.height != viewport.height) return Status::Unsupported;
  const int32_t delta = values[pending.node].scrollY - pending.fromY;
  if (!delta || delta <= -viewport.height || delta >= viewport.height || size_t(viewport.width) > capacity)
    return Status::Unsupported;
  if (!geometryPrepared) {
    const int32_t rows=(std::abs)(delta);
    const Rect exposed{viewport.x,delta>0?viewport.y+viewport.height-rows:viewport.y,viewport.width,rows};
    // Work out all ancestor poses, but shape text and build candidate bands
    // only for this strip. Leave the full-geometry flag unchanged so a
    // declined composition still prepares the ordinary raster snapshot.
    prepareCache(p,values,rasterFrame.current.geometry,-1,&exposed);
  }
  const VerticalScrollComposition scroll{damage, delta, tileBuffers[0], capacity, renderVerticalScrollStrip, this};
  const auto status = panel.composeVerticalScrollFrame(scroll);
  if (status == Status::Ok) {
    ++stats.verticalScrollReuseFrames;
    stats.verticalScrollReusePixels += uint64_t(viewport.width) * (viewport.height - (std::abs)(delta));
  }
  return status;
}
