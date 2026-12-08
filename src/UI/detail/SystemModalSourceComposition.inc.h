// Included inside View::Impl. Optional retained-source composition is selected
// before any Native target map. Its sources already exist; cold/repair work
// stays on the ordinary renderer for this frame.
#ifndef NICE_GFX_UI_SYSTEM_MODAL_SOURCE_COMPOSITION
#if NICE_GFX_UI_SYSTEM_MODAL_DIRECT_PHYSICAL
#define NICE_GFX_UI_SYSTEM_MODAL_SOURCE_COMPOSITION 1
#else
#define NICE_GFX_UI_SYSTEM_MODAL_SOURCE_COMPOSITION (NICE_GFX_P4_SYSTEM_MODAL_ACCELERATION_DEFAULT || NICE_GFX_UI_OFFSCREEN_SYSTEM_PANEL)
#endif
#endif
uint64_t offscreenAdmittedOwner=0,offscreenAdmittedRevision=0;
size_t offscreenAdmittedSlot=SIZE_MAX,offscreenBaseSlot=SIZE_MAX;
uint64_t offscreenBaseRevision=0,offscreenMutation=0;
uint32_t offscreenLayout=0;
bool offscreenPreviousComposed=false,offscreenPoseOnly=false;

// Only compare representations of two snapshots of the same live objects.
// A difference (including padding) takes the ordinary copy/validation path.
bool reuseSystemPanelSnapshot(){
  const bool previous=offscreenPreviousComposed;
  offscreenPreviousComposed=false;
  if(!offscreenSystemPanel||!previous||offscreenMutation!=surfaceMutationEpoch||
     offscreenLayout!=inputLayoutEpoch||offscreenAdmittedOwner!=frameSourceOwner||
     rasterFrame.current.page!=&page()||systemModalBaseLive.slot!=offscreenBaseSlot||
     systemModalBaseLive.revision!=offscreenBaseRevision||!systemModalBaseSurface(systemModalBaseLive)||
     systemModalPanelLive.slot!=offscreenAdmittedSlot||systemModalPanelLive.revision!=offscreenAdmittedRevision||
     !systemModalPanelSurface(systemModalPanelLive))return false;
  auto &snapshot=rasterFrame.current.values;const auto &live=state();
  const auto root=systemModalPanelLive.root;
  if(root>=live.size()||live.size()!=snapshot.size())return false;
  snapshot[root].animationY=live[root].animationY;
  return std::memcmp(snapshot.data(),live.data(),live.size()*sizeof(State))==0;
}
Status composeSystemModalSourceFrame(nice_gfx::Backend &backend,bool &geometryPrepared){
#if NICE_GFX_UI_SYSTEM_MODAL_SOURCE_COMPOSITION && NICE_GFX_UI_SYSTEM_MODAL_BASE_LEASE && NICE_GFX_UI_SYSTEM_MODAL_PANEL_CACHE
  if(!project||!rasterFrame.current.page||!backend.frameOpen()||backend.busy()||!backend.supportsFrameBlit()||
     refresh->busy()||!refresh->pendingRegions()||refresh->pixelBudget()||renderBudget.maxPixelsPerTick||
     displayPolicy.monochrome||circularKeyboard||snapshotTransition||rasterFrame.preview.page||
     snapshotSurface||previewSurface||snapshotAnimationSurface||snapshotAnimationLayerCount||coldFadeSurface||seedSurface||
     snapshotInput||snapshotKeyboard.visible||snapshotPressed>=0||softInput.node>=0||suspendedSystemInput||editNode>=0||
     modalFocusBlocksComposition()||(!offscreenSystemPanel&&snapshotMenuEnabled)||snapshotMenuVisible||snapshotMarqueeId||
     buildingSurface||foregroundCapture||nativeCacheRepairing||systemModalPanelBuilding||renderingViewport||
     groupMotion.active||groupMotion.prepared||backPrepared||backOffset||snapshotBackOffset||menuMoving()||
     nativePrefixLimit>=0||behaviorVisuals.size()!=1||systemModalBaseRepairPending||systemModalBaseClosingFinal||
     systemModalBaseFrameSuppressed||systemModalPanelOverlap.active)return Status::Unsupported;
  auto *base=systemModalBaseSurface(systemModalBaseFrame);
  if(!base||base->page!=rasterFrame.current.page||systemModalBaseFrameKinds.size()!=base->page->count||
     (!offscreenSystemPanel&&!validSystemModalBase(*base,systemModalBaseFrame.root,systemModalBaseFrame.bar,systemModalBaseFrameKinds))||
     (snapshotGroupIndex>=0&&snapshotGroup.indicatorHeight))return Status::Unsupported;
  const auto &p=*rasterFrame.current.page;const auto &values=rasterFrame.current.values;
  const auto root=systemModalBaseFrame.root,bar=systemModalBaseFrame.bar;
  if(!p.width||!p.height||size_t(p.height)>SIZE_MAX/size_t(p.width)/2||root>=p.count||bar>=p.count||
     values.size()!=p.count)return Status::Unsupported;
  const auto &visual=behaviorVisuals.front();
  if(visual.root!=root||visual.kind!=BehaviorKind::Modal||visual.motion!=DialogMotion::Spring||visual.reveal!=1024)
    return Status::Unsupported;
  if(!offscreenPoseOnly)for(uint16_t i=0;i<p.count;++i){
    const auto &v=values[i];
    if(v.animating||v.animationPending||(v.imageOverride&&visible(p,values,i)))return Status::Unsupported;
  }
  const int32_t ax=backend.windowAlignmentX(),ay=backend.windowAlignmentY();if(ax<=0||ay<=0)return Status::Unsupported;
  for(size_t i=0;i<refresh->pendingRegions();++i){DirtyRect r;
    if(!refresh->pendingRegion(i,r)||r.x<0||r.y<0||r.width<=0||r.height<=0||
       int64_t(r.x)+r.width>p.width||int64_t(r.y)+r.height>p.height||
       r.x%ax||r.y%ay||r.width%ax||r.height%ay)return Status::Unsupported;
  }
  Rect pose=visual.visual;
  const Rect screen{0,0,p.width,p.height};
  const Rect foreground=intersect(pose,screen);
  if(pose.x||pose.width!=p.width||pose.height!=p.height||pose.y<=-int32_t(p.height)||
     (!offscreenSystemPanel&&pose.y>0)||pose.y!=values[root].animationY||foreground.height<=0)return Status::Unsupported;
  const auto &chrome=base->geometry.nodes[bar];
  if(!modalBaseContains(foreground,chrome.rect)){
    if(!offscreenSystemPanel)return Status::Unsupported;
    for(uint16_t i=0;i<p.count;++i)if(systemModalBaseFrameKinds[i]==1 &&
        !sameSurfaceNode(base->key[i],values[i]))return Status::Unsupported;
  }
  auto *front=systemModalPanelSurface(systemModalPanelLive);
  // After admission, a pure root translation changes only the intersection
  // and source offset. Reuse the normalized geometry while its full ink key,
  // resource revision, host layout and immutable page still match.
  bool translated=offscreenSystemPanel&&front&&front!=base&&
      offscreenAdmittedOwner==frameSourceOwner&&offscreenAdmittedSlot==systemModalPanelLive.slot&&
      offscreenAdmittedRevision==front->pixelsRevision&&systemModalPanelLive.root==root&&
      !systemModalPanelLive.sharedSource&&front->page==&p&&front->key.size()==p.count&&
      sameSurfaceNode(front->key[0],values[0]);
  if(translated&&!offscreenPoseOnly){
    for(uint16_t i=1;i<p.count&&translated;++i)if(systemModalBaseFrameKinds[i]==2){
      const auto &oldNode=front->key[i],&node=values[i];
      translated=oldNode.parent==node.parent&&oldNode.kind==node.kind&&oldNode.styleIndex==node.styleIndex&&
        oldNode.implicitInput==node.implicitInput&&sameSystemModalPanelNode(i,oldNode,node,root);
      if(translated&&componentCount&&p.nodes[i].kind==Kind::Button){
        const auto old=componentPaint(p,front->key,p.nodes[i].id),now=componentPaint(p,values,p.nodes[i].id);
        translated=old.selected==now.selected&&old.expanded==now.expanded;
      }
    }
  }
  if(translated){
    systemModalPanelFrame=systemModalPanelLive;systemModalPanelFrame.target=pose;
  }else{
    if(!geometryPrepared){prepareFrameGeometry(p,values,rasterFrame.current.geometry);geometryPrepared=true;}
    const auto &geometry=rasterFrame.current.geometry.nodes;if(geometry.size()!=p.count)return Status::Unsupported;
    const auto &panel=geometry[root],&liveBar=geometry[bar];
    if(!panel.visible||panel.alpha!=255||!modalBaseSameRect(pose,panel.rect)||
       !modalBaseSameRect(behaviorPaintRect(root,panel.rect),pose)||!modalBaseContains(panel.clip,foreground)||
       !liveBar.visible||liveBar.alpha!=255||liveBar.rect.x||liveBar.rect.y||liveBar.rect.width!=p.width||
       liveBar.rect.height<=0||!modalBaseContains(liveBar.clip,liveBar.rect)||
       !modalBaseSameRect(liveBar.rect,chrome.rect))return Status::Unsupported;
    prepareSystemModalPanelFrame(nullptr,!offscreenSystemPanel,offscreenSystemPanel);
    front=systemModalPanelSurface(systemModalPanelFrame);
  }
  if(!front||front==base||systemModalPanelFrame.sharedSource||systemModalPanelFrame.owner!=frameSourceOwner||
     systemModalPanelFrame.page!=systemModalBaseFrame.page||systemModalPanelFrame.root!=root||
     !modalBaseSameRect(systemModalPanelFrame.target,pose)||front->page!=&p||
     !front->pixels||!base->pixels)return Status::Unsupported;
  OpaqueFrameComposition composition;
  composition.background=backendFrameSource(*base);composition.foreground=backendFrameSource(*front);
  composition.foregroundArea={foreground.x,foreground.y,foreground.width,foreground.height};
  composition.sourceX=foreground.x-pose.x;composition.sourceY=foreground.y-pose.y;
  composition.backgroundKeep=uint8_t(255u-visual.dim);
  Status status;
  {RenderTimer timer(*this);status=backend.composeOpaqueFrame(composition);}
  if(status==Status::Ok){
    if(offscreenSystemPanel){
      offscreenAdmittedOwner=frameSourceOwner;offscreenAdmittedSlot=systemModalPanelFrame.slot;
      offscreenAdmittedRevision=front->pixelsRevision;
      offscreenBaseSlot=systemModalBaseFrame.slot;offscreenBaseRevision=base->pixelsRevision;
      offscreenMutation=surfaceMutationEpoch;offscreenLayout=inputLayoutEpoch;offscreenPreviousComposed=true;
    }
    ++surfaceStats.hits; // The opaque panel source was actually consumed.
    if(foreground.width!=p.width||foreground.height!=p.height){
      ++surfaceStats.hits;systemModalBaseFramePainted=true;++stats.systemModalBaseFrames;
    }
  }
  // Unsupported is a pre-write refusal. A failed accepted composition is an
  // actual error; the caller aborts/drains instead of painting another frame.
  return status;
#else
  (void)backend;(void)geometryPrepared;return Status::Unsupported;
#endif
}
