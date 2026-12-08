// Included inside View::Impl. The caller explicitly provides exclusive RGB565
// memory. It is populated from an idle snapshot and stays independent of the
// live Pager index, gesture lifecycle, layout, hit testing and focus state.
#if NICE_GFX_UI_RETAINED_PAGER
struct PagerCache {
  static constexpr uint8_t MaxPanes=8;
  Id id=0;
  uint16_t *storage=nullptr;
  size_t capacity=0;
  const PageDesc *page=nullptr;
  uint16_t node=NoParent,end=NoParent;
  uint8_t count=0,ready=0;
  Rect viewport{},damageBand{};
  RetainedVector<State> key, underlayKey;
  std::unique_ptr<uint16_t,void(*)(void*)> underlay{nullptr,platform::freeUiMemory};
  std::unique_ptr<uint8_t,void(*)(void*)> coverage{nullptr,platform::freeUiMemory};
  uint64_t owner=0,revision=0;
  uint32_t warmEpoch=0;
  bool capturing=false,inspected=false,transparent=false;
} pagerCache;

static bool pagerCacheSameRect(Rect a,Rect b) {
  return a.x==b.x&&a.y==b.y&&a.width==b.width&&a.height==b.height;
}

bool ordinaryPagerCacheContext() const {
  return pagerCache.storage&&!pagerCache.capturing&&!displayPolicy.monochrome&&!displayPolicy.slowRefresh&&
    !transition.active&&!groupMotion.active&&!backPrepared&&!backAnimation.active&&
    !softInput.visible&&!keyInput&&!focusStyleCount&&!menuMotionConfigured&&!systemChromeDragging&&behaviorVisuals.empty();
}

bool pagerCacheOrdinaryNode(const PageDesc &p,const RetainedVector<State> &values,int i,bool translated=false) const {
  const auto &n=p.nodes[i];const auto &v=values[i];
  if(v.kind!=n.kind||v.parent!=n.parent||(v.dynamic&&!translated)||v.animating||v.animationPending||
     v.opacity!=255||v.instrument||n.instrument||viewportOverlayRoot(p,i))return false;
  if(!n.motion)return true;
  const auto &pose=motionPose(p,values,i);
  return pose.scale==1024&&pose.rotation%360==0&&pose.reveal==1024;
}

bool pagerCachePaneTranslation(const PageDesc &p,const RetainedVector<State> &values,int pager,int node) const {
  const auto &dynamic=values[node].dynamic;
  if(!dynamic||dynamic->styleOverride||!dynamic->boundsOverride||
     dynamic->width!=authoredRect(p,node).width||dynamic->height!=authoredRect(p,node).height)return false;
  int pane=node;
  while(values[pane].parent!=NoParent&&values[pane].parent!=pager)pane=values[pane].parent;
  // The direct pane still has the compiled stride and clip. Dynamic tiles
  // stay inside that pane; their immutable poses participate in the key.
  if(pane==node||values[pane].parent!=pager)return false;
  const Rect tile=layoutRect(p,values,node);
  return pagerCacheSameRect(tile,intersect(tile,layoutRect(p,values,pane)));
}

bool pagerCacheLayout(const PageDesc &p,const RetainedVector<State> &values,int i,uint16_t end,
                      Rect &viewport,uint8_t &count,bool &transparent) const {
  if(pagerCache.id!=p.nodes[i].id||p.nodes[i].kind!=Kind::Pager||!visible(p,values,i))return false;
  const Rect bounds=poseRect(p,values,i);
  viewport=childBox(p,values,i,bounds);
  if(viewport.width<=0||viewport.height<=0||!pagerCacheSameRect(viewport,intersect(viewport,clip(p,values,i)))||
     uint64_t(viewport.width)*viewport.height>pagerCache.capacity)return false;

  for(int at=i;at>=0;at=values[at].parent==NoParent?-1:values[at].parent)
    if(!pagerCacheOrdinaryNode(p,values,at)||(values[at].flags&Disabled))return false;
  const auto &pagerStyle=styleFor(p,values,i);
  // Keep the indicator entirely outside the body, including on styled Pagers.
  if(pagerStyle.paddingTop||pagerStyle.paddingRight||pagerStyle.paddingBottom||pagerStyle.paddingLeft)return false;
  uint16_t color=0;
  count=0;transparent=false;
  constexpr uint16_t alpha=Transparent|ActiveTransparent|DisabledTransparent;

  for(uint16_t at=uint16_t(i+1);at<end;++at){
    const auto &n=p.nodes[at];
    const auto &v=values[at];
    if(!pagerCacheOrdinaryNode(p,values,at,pagerCachePaneTranslation(p,values,i,at))||componentFor(at))return false;
    if(v.kind==Kind::Media){
      // Compiled stills can be captured with their exact rounded corner clips.
      if(v.imageOverride||v.mediaFrame||!n.media||n.media->frames!=1)return false;
    }else if(v.kind!=Kind::Container&&v.kind!=Kind::Button&&v.kind!=Kind::Icon&&v.kind!=Kind::Text&&v.kind!=Kind::Label)return false;
    if(v.parent!=i)continue;
    if(count==PagerCache::MaxPanes||v.kind!=Kind::Container||!(v.flags&Clip)||
       (v.flags&(Hidden|Disabled))||((v.flags&alpha)!=0&&(v.flags&alpha)!=alpha))return false;
    const bool clear=(v.flags&alpha)==alpha;
    if(count&&clear!=transparent)return false;
    transparent=clear;
    const auto &style=styleFor(p,values,at);
    if(style.radius||style.gradient||style.borderWidth||style.paddingTop||style.paddingRight||
       style.paddingBottom||style.paddingLeft||(!clear&&count&&style.background!=color))return false;
    color=style.background;const Rect paneRect=poseRect(p,values,at);
    if(paneRect.y!=viewport.y||paneRect.width!=viewport.width||paneRect.height!=viewport.height||
       int64_t(paneRect.x)+values[i].scrollX!=int64_t(viewport.x)+int64_t(count)*viewport.width)return false;
    ++count;
  }
  if(count<2||uint64_t(viewport.width)*viewport.height*count>pagerCache.capacity)return false;
  if(transparent&&((values[i].flags&alpha)!=alpha||pagerStyle.radius||pagerStyle.gradient||pagerStyle.borderWidth))return false;
  // Unrelated higher paint would overlay this borrowed atlas. Lower layers
  // are completely covered by opaque panes. Viewport overlays always paint
  // after normal content regardless of descriptor order.
  for(uint16_t at=0;at<p.count;++at){
    if((at>=i&&at<end)||!visible(p,values,at))continue;
    if(at<end&&!viewportOverlayDepth(p,values,at)){
      if(transparent&&!pagerCacheOrdinaryNode(p,values,at)){
        const Rect lower=intersect(intersect(rect(p,values,at),clip(p,values,at)),viewport);
        if(lower.width>0&&lower.height>0)return false;
      }
      continue;
    }
    const Rect painted=intersect(rect(p,values,at),clip(p,values,at));
    const Rect overlap=intersect(painted,viewport);
    if(overlap.width>0&&overlap.height>0)return false;
  }
  return true;
}

Rect pagerCacheDamageBand(const PageDesc &p,const RetainedVector<State> &values,int i,uint16_t end,Rect viewport) const {
  // All certified pane roots paint the same flat plate and their clips meet
  // exactly at each moving boundary. Only descendant ink can change in Y.
  constexpr uint16_t transparent=Transparent|ActiveTransparent|DisabledTransparent;
  int32_t top=viewport.y+viewport.height,bottom=viewport.y;
  for(uint16_t node=uint16_t(i+1);node<end;++node){
    const auto &value=values[node];
    if(value.parent==i||!visible(p,values,node))continue;
    const auto &style=styleFor(p,values,node);
    if((value.flags&transparent)==transparent&&!style.borderWidth&&
       (value.kind==Kind::Container||(value.kind==Kind::Button&&!*value.text.c_str())))continue;
    // Ignore X: either adjacent pane can reveal a painter during the drag.
    const Rect bounds=poseRect(p,values,node);
    const int32_t from=std::max(viewport.y,bounds.y);
    const int32_t to=int32_t(std::min<int64_t>(int64_t(viewport.y)+viewport.height,int64_t(bounds.y)+bounds.height));
    if(bounds.width>0&&to>from){top=std::min(top,from);bottom=std::max(bottom,to);}
  }
  return bottom>top?Rect{viewport.x,top,viewport.width,bottom-top}:viewport;
}

bool pagerCacheKeyMatches(const PageDesc &p,const RetainedVector<State> &values,int i,uint16_t end) const {
  if(pagerCache.page!=&p||pagerCache.node!=i||pagerCache.end!=end||pagerCache.key.size()!=size_t(end-i-1))return false;
  for(uint16_t at=uint16_t(i+1);at<end;++at)if(!sameSurfaceNode(pagerCache.key[at-i-1],values[at]))return false;
  if(pagerCache.transparent){
    if(pagerCache.underlayKey.size()!=size_t(i))return false;
    for(int at=0;at<i;++at)if(!sameSurfaceNode(pagerCache.underlayKey[at],values[at]))return false;
  }
  return true;
}

bool retainedPagerBodyDamage(int i,Rect &viewport) const {
  if(!ordinaryPagerCacheContext()||pagerCache.ready!=pagerCache.count||!pagerCache.ready||pagerCache.node!=i||
     pagerCache.page!=&page()||!pagerCacheKeyMatches(page(),state(),i,pagerCache.end))return false;
  uint8_t count=0;bool transparent=false;
  if(!pagerCacheLayout(page(),state(),i,pagerCache.end,viewport,count,transparent)||count!=pagerCache.count||
     transparent!=pagerCache.transparent||
     !pagerCacheSameRect(viewport,pagerCache.viewport))return false;
  viewport=pagerCache.damageBand;
  return true;
}

enum class PagerSnapshotAdmission {Ready, Unavailable, Snapshot, Key, Layout};

PagerSnapshotAdmission retainedPagerSnapshotAdmission() const {
  if(!pagerCache.ready||pagerCache.ready!=pagerCache.count||pagerCache.page!=rasterFrame.current.page)
    return PagerSnapshotAdmission::Unavailable;
  if(!ordinaryPagerCacheContext()||buildingSurface||foregroundCapture||nativeCacheRepairing||snapshotTransition||
     rasterFrame.preview.page||snapshotPressed>=0||snapshotInput||snapshotKeyboard.visible||snapshotGroupIndex>=0)
    return PagerSnapshotAdmission::Snapshot;
  const auto &p=*rasterFrame.current.page;const auto &values=rasterFrame.current.values;const int i=pagerCache.node;
  Rect viewport;uint8_t count=0;bool transparent=false;
  if(values.size()!=p.count||!pagerCacheKeyMatches(p,values,i,pagerCache.end))return PagerSnapshotAdmission::Key;
  if(!pagerCacheLayout(p,values,i,pagerCache.end,viewport,count,transparent)||count!=pagerCache.count||
     transparent!=pagerCache.transparent||!pagerCacheSameRect(pagerCache.viewport,viewport))
    return PagerSnapshotAdmission::Layout;
  return PagerSnapshotAdmission::Ready;
}

FrameSource retainedPagerSource(uint8_t index) const {
  const auto &v=pagerCache.viewport;
  const auto *pixels=pagerCache.storage+size_t(index)*size_t(v.width)*size_t(v.height);
  return FrameSource(PixelView(pixels,v.width,v.height),pagerCache.owner,pagerCache.revision);
}

bool retainedPagerDamageFits(const DirtyRect &area,int32_t alignX,int32_t alignY) const {
  const auto &band=pagerCache.damageBand;
  return area.width>0&&area.height>0&&!(area.x%alignX||area.y%alignY||area.width%alignX||area.height%alignY)&&
    pagerCacheSameRect(intersect({area.x,area.y,area.width,area.height},band),{area.x,area.y,area.width,area.height});
}

bool retainedPagerRepaintCandidate(const Backend &panel,const DirtyRect *regions,size_t count) const {
  if(!regions||!count||count>16||circularKeyboard||!panel.supportsFrameBlit()||
     (pagerCache.transparent?!panel.supportsCachedDeckComposition():!panel.supportsCachedPagerComposition()))return false;
  const int32_t alignX=panel.windowAlignmentX(),alignY=panel.windowAlignmentY();
  if(alignX<=0||alignY<=0)return false;
  for(size_t index=0;index<count;++index)
    if(!retainedPagerDamageFits(regions[index],alignX,alignY))return false;
  if(retainedPagerSnapshotAdmission()!=PagerSnapshotAdmission::Ready)return false;
  if(pagerCache.transparent&&(!pagerCache.underlay||!pagerCache.coverage))return false;
  const int32_t scroll=rasterFrame.current.values[pagerCache.node].scrollX;
  return scroll>=0&&int64_t(scroll)<=int64_t(pagerCache.count-1)*pagerCache.viewport.width;
}

Status composeBackendRetainedPager(Backend &panel) {
  if(!pagerCache.storage)return Status::Unsupported;
  auto &admission=stats.retainedPagerAdmission;
  ++admission.attempts;
  if(!pagerCache.page||pagerCache.page!=rasterFrame.current.page){++admission.unavailable;return Status::Unsupported;}
  if((pagerCache.transparent?!panel.supportsCachedDeckComposition():!panel.supportsCachedPagerComposition())||
     !panel.supportsFrameBlit()){
    ++admission.backend;return Status::Unsupported;
  }
  if(circularKeyboard){++admission.snapshot;return Status::Unsupported;}
  switch(retainedPagerSnapshotAdmission()) {
    case PagerSnapshotAdmission::Ready: break;
    case PagerSnapshotAdmission::Unavailable: ++admission.unavailable;return Status::Unsupported;
    case PagerSnapshotAdmission::Snapshot:
      ++admission.snapshot;
      if(snapshotPressed>=0)++admission.pressed;
      if(snapshotGroupIndex>=0)++admission.navigationGroup;
      return Status::Unsupported;
    case PagerSnapshotAdmission::Key: ++admission.key;return Status::Unsupported;
    case PagerSnapshotAdmission::Layout: ++admission.layout;return Status::Unsupported;
  }
  const auto &viewport=pagerCache.viewport;const auto &band=pagerCache.damageBand;
  const size_t count=refresh->pendingRegions();
  const int32_t alignX=panel.windowAlignmentX(),alignY=panel.windowAlignmentY();
  if(!count||count>16||alignX<=0||alignY<=0){++admission.damage;return Status::Unsupported;}
  uint64_t pixels=0;
  for(size_t index=0;index<count;++index){
    DirtyRect area;
    if(!refresh->pendingRegion(index,area)||!retainedPagerDamageFits(area,alignX,alignY)){
      ++admission.damage;return Status::Unsupported;
    }
    pixels+=area.pixels();
  }
  RenderTimer timer(*this);
  const int32_t scroll=rasterFrame.current.values[pagerCache.node].scrollX;
  const DirtyRect bounds{viewport.x,viewport.y,viewport.width,viewport.height};
  Status result;
  if(pagerCache.transparent){
    if(!pagerCache.underlay||!pagerCache.coverage){++admission.unavailable;return Status::Unsupported;}
    if(scroll<0||scroll>int32_t(pagerCache.count-1)*viewport.width){++admission.layout;return Status::Unsupported;}
    const size_t panePixels=size_t(viewport.width)*viewport.height;
    const auto first=uint8_t(scroll/viewport.width);
    CachedDeckLayer layers[2];
    size_t count=0;
    for(uint8_t index=first;index<pagerCache.count&&count<2;++index){
      const auto x=viewport.x+int32_t(index)*viewport.width-scroll;
      if(x>=viewport.x+viewport.width)break;
      auto &layer=layers[count++];
      layer.area={x,viewport.y,viewport.width,viewport.height};layer.clip=bounds;
      layer.pixels={pagerCache.storage+size_t(index)*panePixels,size_t(viewport.height),size_t(viewport.width)};
      layer.alpha=pagerCache.coverage.get()+size_t(index)*panePixels;
    }
    result=panel.composeCachedDeckFrame({{pagerCache.underlay.get(),size_t(viewport.height),size_t(viewport.width)},
      bounds,layers,count});
  }else{
    FrameSource panes[PagerCache::MaxPanes];
    for(uint8_t index=0;index<pagerCache.count;++index)panes[index]=retainedPagerSource(index);
    result=panel.composeCachedPagerFrame(panes,pagerCache.count,bounds,
      {band.x,band.y,band.width,band.height},scroll);
  }
  if(result==Status::Ok){
    ++admission.composed;
    stats.renderedTiles+=count;stats.renderedPixels+=pixels;
    stats.retainedPagerCompositions+=count;stats.retainedPagerPixels+=pixels;
  }else if(result==Status::Unsupported)++admission.backend;
  return result;
}

bool paintRetainedPager(const DirtyRect &area,uint16_t *pixels,size_t stride) {
  if(pagerCache.transparent)return false;
  const Rect viewport=pagerCache.viewport;
  if(!pagerCacheSameRect(intersect({area.x,area.y,area.width,area.height},viewport),{area.x,area.y,area.width,area.height})||
     retainedPagerSnapshotAdmission()!=PagerSnapshotAdmission::Ready)return false;
  const auto &values=rasterFrame.current.values;const int i=pagerCache.node;const auto count=pagerCache.count;
  const size_t panePixels=size_t(viewport.width)*viewport.height;
  const PixelView empty(nullptr,0);
  PixelView panes[PagerCache::MaxPanes]={empty,empty,empty,empty,empty,empty,empty,empty};
  for(uint8_t page=0;page<count;++page)
    panes[page]=PixelView(pagerCache.storage+size_t(page)*panePixels,viewport.width,viewport.height);
  const size_t available=size_t(area.height-1)*stride+area.width;
  const bool composed=detail::composeRetainedPager(panes,count,values[i].scrollX,
    DirtyRect(viewport.x,viewport.y,viewport.width,viewport.height),area,pixels,available,stride,renderOrder);
  if(composed){++stats.retainedPagerCompositions;stats.retainedPagerPixels+=area.pixels();}
  return composed;
}

Status captureTransparentPagerPane(int first,int end,const DirtyRect &body,uint16_t *destination) {
  const size_t pixels=body.pixels();
  using ImageMemory=std::unique_ptr<uint16_t,void(*)(void*)>;
  ImageMemory black{static_cast<uint16_t*>(platform::allocateRetained(pixels*2)),platform::freeUiMemory};
  ImageMemory white{static_cast<uint16_t*>(platform::allocateRetained(pixels*2)),platform::freeUiMemory};
  if(!black||!white)return Status::NoMemory;
  if(!pagerCache.ready){
    pagerCache.underlay.reset(static_cast<uint16_t*>(platform::allocateRetained(pixels*2)));
    pagerCache.coverage.reset(static_cast<uint8_t*>(platform::allocateRetained(pixels*pagerCache.count)));
    if(!pagerCache.underlay||!pagerCache.coverage)return Status::NoMemory;
    nativePrefixLimit=first;
    const auto base=render(this,body,black.get(),body.width);
    if(base!=Status::Ok)return base;
    rotateHomeDeckPixels(pagerCache.underlay.get(),black.get(),body.width,body.height);
  }

  // Capture just the moving descendants against two distinct mattes. The
  // fast path accepts exact opaque and clear pixels; blended ink uses normal
  // rendering so it can mix with the wallpaper at its actual screen position.
  const auto paintMatte=[&](uint16_t *output,uint16_t fill){
    std::fill_n(output,pixels,fill);
    const auto attached=canvas.attach(body,output,pixels,body.width,PixelOrder::Native);
    if(attached!=Status::Ok)return attached;
    canvas.setNativeFillHandler(nullptr,nullptr);
    paintCache=&rasterFrame.current.geometry;
    const Rect bounds{body.x,body.y,body.width,body.height};
    Status result=Status::Ok;
    for(int i=first+1;i<end;++i){
      const auto &node=paintCache->nodes[i];
      if(!node.visible||!node.alpha)continue;
      const auto clipped=intersect(bounds,intersect(node.rect,node.clip));
      if(clipped.width<=0||clipped.height<=0)continue;
      if(node.alpha!=255){result=Status::Unsupported;break;}
      canvas.setViewport(clipped.x,clipped.y,clipped.width,clipped.height,false);
      paintNode(i,clipped);
    }
    canvas.detach();
    return result;
  };
  const auto dark=paintMatte(black.get(),0);
  if(dark!=Status::Ok)return dark;
  const auto light=paintMatte(white.get(),UINT16_MAX);
  if(light!=Status::Ok)return light;
  auto *mask=pagerCache.coverage.get()+size_t(pagerCache.ready)*pixels;
  for(int32_t x=0;x<body.width;++x)for(int32_t y=0;y<body.height;++y){
    const size_t source=size_t(y)*body.width+x;
    const size_t target=size_t(x)*body.height+body.height-1-y;
    const auto color=black.get()[source],matte=white.get()[source];
    if(color!=matte&&(color!=0||matte!=UINT16_MAX))return Status::Unsupported;
    mask[target]=color==matte?255:0;
    destination[target]=color;
  }
  return Status::Ok;
}

bool warmRetainedPager() {
  if(!ordinaryPagerCacheContext()||!project||processing||updateDepth||down||refresh->busy()||refresh->dirty()||
     animation.active||inertia.active||behaviorMoving()||menuMoving()||animationsRunning())return false;
  if(pagerCache.inspected&&pagerCache.warmEpoch==surfaceMutationEpoch)return false;
  const auto &p=page();const auto &values=state();const int i=find(pagerCache.id);
  if(i<0||!prepareSubtreeRanges()||subtreeEnds[i]==NoParent)return false;
  const uint16_t end=subtreeEnds[i];
  Rect viewport;uint8_t count=0;bool transparent=false;
  auto *panel=nice_gfx::detail::DisplayAccess::panel(display);
  if(!pagerCacheLayout(p,values,i,end,viewport,count,transparent)||
     (transparent&&(!panel||!panel->supportsCachedDeckComposition()))){
    pagerCache.warmEpoch=surfaceMutationEpoch;pagerCache.inspected=true;return false;
  }
  if(!pagerCacheKeyMatches(p,values,i,end)||!pagerCacheSameRect(viewport,pagerCache.viewport)||count!=pagerCache.count||
     transparent!=pagerCache.transparent){
    pagerCache.page=&p;pagerCache.node=uint16_t(i);pagerCache.end=end;pagerCache.count=count;pagerCache.ready=0;pagerCache.viewport=viewport;
    pagerCache.transparent=transparent;pagerCache.underlay.reset();pagerCache.coverage.reset();
    pagerCache.underlayKey.clear();
    if(transparent)pagerCache.underlayKey.assign(values.begin(),values.begin()+i);
    if(!++pagerCache.revision)++pagerCache.revision;
    pagerCache.damageBand=pagerCacheDamageBand(p,values,i,end,viewport);
    pagerCache.key.assign(values.begin()+i+1,values.begin()+end);
    for(auto &value:pagerCache.key)value.text.owned.reset();
  }
  if(pagerCache.ready==count){pagerCache.warmEpoch=surfaceMutationEpoch;pagerCache.inspected=true;return false;}
  const size_t panePixels=size_t(viewport.width)*viewport.height;
  uint16_t *destination=pagerCache.storage+panePixels*pagerCache.ready;

  struct Scope {
    Impl &s;const PageDesc *page;const Surface *animation,*surface;FrameCache *paint;
    bool repair,full,input,keyboard,transition;int press,focus,group,limit;int32_t back;Id focusId;PixelOrder order;
    explicit Scope(Impl &owner):s(owner),page(s.rasterFrame.current.page),animation(s.snapshotAnimationSurface),
      surface(s.snapshotSurface),paint(s.paintCache),repair(s.nativeCacheRepairing),full(s.renderingFullFrameSurface),input(s.snapshotInput),
      keyboard(s.snapshotKeyboard.visible),transition(s.snapshotTransition),
      press(s.snapshotPressed),focus(s.snapshotFocus),group(s.snapshotGroupIndex),
      limit(s.nativePrefixLimit),back(s.snapshotBackOffset),
      focusId(s.snapshotFocusId),order(s.renderOrder){
      s.pagerCache.capturing=true;s.snapshotAnimationSurface=s.snapshotSurface=nullptr;s.nativeCacheRepairing=true;
      s.renderingFullFrameSurface=true;s.renderOrder=PixelOrder::Native;s.snapshotInput=false;s.snapshotKeyboard.visible=false;
      s.snapshotPressed=s.snapshotFocus=s.snapshotGroupIndex=-1;s.snapshotFocusId=0;
      s.snapshotTransition=false;s.snapshotBackOffset=0;
    }
    ~Scope(){
      s.rasterFrame.release();s.rasterFrame.current.page=page;s.paintCache=paint;
      s.snapshotAnimationSurface=animation;s.snapshotSurface=surface;s.nativeCacheRepairing=repair;s.renderingFullFrameSurface=full;
      s.renderOrder=order;s.snapshotInput=input;s.snapshotKeyboard.visible=keyboard;
      s.snapshotPressed=press;s.snapshotFocus=focus;s.snapshotGroupIndex=group;s.snapshotFocusId=focusId;
      s.snapshotTransition=transition;s.snapshotBackOffset=back;s.nativePrefixLimit=limit;s.pagerCache.capturing=false;
    }
  } scope(*this);
  rasterFrame.current.page=&p;rasterFrame.current.values=values;
  rasterFrame.current.values[i].scrollX=int32_t(pagerCache.ready)*viewport.width;
  rasterFrame.current.motions=pageMotions[history.back()];
  prepareCache(p,rasterFrame.current.values,rasterFrame.current.geometry);
  const uint64_t priorTiles=stats.renderedTiles,priorPixels=stats.renderedPixels;
  const DirtyRect bounds(viewport.x,viewport.y,viewport.width,viewport.height);
  const auto result=transparent?captureTransparentPagerPane(i,end,bounds,destination):
    render(this,bounds,destination,viewport.width);
  stats.renderedTiles=priorTiles;stats.renderedPixels=priorPixels;
  if(result==Status::Ok){
    if(!transparent&&panel&&panel->supportsCachedPagerComposition()){
      const auto &band=pagerCache.damageBand;
      panel->cachePagerPane(retainedPagerSource(pagerCache.ready),{0,band.y-viewport.y,band.width,band.height});
    }
    ++pagerCache.ready;++stats.retainedPagerCaptures;
  }
  else {pagerCache.warmEpoch=surfaceMutationEpoch;pagerCache.inspected=true;}
  return true;
}
#endif
