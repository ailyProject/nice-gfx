// Included inside View::Impl after the shared behavior lifecycle.
enum class HomeOverlayGesture : uint8_t { None, Open, Home, Back, BackGrab };
enum class HomeSwipeFinish : uint8_t { None, Home, Back, Overview, Restore };
const char *homeOverlayRoute=nullptr,*homeOverlaySourcePath=nullptr;
Id homeOverlayRoot=0,homeOverlayDesktop=0;
HomeOverlayGesture homeOverlayGesture=HomeOverlayGesture::None;
HomeSwipeFinish homeSwipeFinish=HomeSwipeFinish::None;
RouteAction homeSwipeOverviewAction=RouteAction::None;
bool homeOverlayTemporary=false,homeOverlayReturn=false;
bool homeOverlayAndroid=false,homeOverlayPauseArmed=false,homeOverlayContactUncertain=false;
int32_t homeOverlayPauseX=0,homeOverlayPauseY=0;
uint32_t homeOverlayPauseSince=0;
Rect homeSwipeCloseFrom{};
uint16_t homeSwipeBackdrop=0;
int32_t homeSwipeDesktopOffset=0,homeSwipeDesktopBase=0,homeSwipeDesktopFrom=0,homeSwipeDesktopRestore=0;
uint32_t homeSwipeDesktopRestoreAt=0;
int32_t homeSwipeOverlayOffset=0;
bool homeSwipeRestoring=false,homeSwipeWorkspaceZoom=false;
uint8_t homeSwipeRestoreOpacity=255;

struct HomeOverlayUnderlay {
  uint16_t parent=NoParent,first=NoParent,level=0;
  uint16_t roots[3]={NoParent,NoParent,NoParent};
  uint16_t titles[4]={NoParent,NoParent,NoParent,NoParent};
  uint16_t images[3]={NoParent,NoParent,NoParent};
  uint16_t cutoff=NoParent,footer=NoParent;
  uint64_t revision=0;
  Rect area{};
  std::unique_ptr<uint16_t,void(*)(void*)> pixels{nullptr,platform::freeUiMemory};
  RetainedVector<State> key;
  std::vector<uint16_t> statusRoots;
  std::vector<uint8_t> statusNodes,prefixNodes;
  bool building=false,frame=false;

  bool prefix(uint16_t node,unsigned depth) const {
    return (node<statusNodes.size()&&statusNodes[node])||depth<level||(depth==level&&node<cutoff);
  }
};
HomeOverlayUnderlay homeUnderlay;
#include "HomeOverlayThumbnailRows.inc.h"
#include "HomeOverlayDeck.inc.h"

void prepareHomeOverlayUnderlay(bool &geometryPrepared) {
  auto &underlay=homeUnderlay;underlay.frame=false;
  if(underlay.first==NoParent)return;
  const auto *overlay=shownHomeOverlay();
  if(!overlay){clearHomeThumbnailOwners();clearHomeDeckOwners();return;}
  if(snapshotTransition||
     snapshotInput||snapshotKeyboard.visible||buildingSurface||renderBudget.maxPixelsPerTick||
     (underlay.footer==NoParent&&behaviorVisualMoving())||behaviorVisuals.size()>1||displayPolicy.monochrome)return;
  const auto &p=*rasterFrame.current.page;
  const auto &values=rasterFrame.current.values;
  const auto base=underlay.footer==NoParent?layoutRect(p,values,underlay.parent):Rect{0,0,p.width,p.height};
  const auto area=intersect(base,{0,0,p.width,p.height});
  if(area.width<=0||area.height<=0)return;
  const uint16_t level=viewportOverlayDepth(p,values,underlay.cutoff);
  if(underlay.prefixNodes.size()!=p.count||underlay.level!=level){
    underlay.prefixNodes.resize(p.count);
    for(uint16_t i=0;i<p.count;++i)
      underlay.prefixNodes[i]=underlay.prefix(i,viewportOverlayDepth(p,values,i));
  }
  if(snapshotPressed>=0){
    const uint16_t depth=viewportOverlayDepth(p,values,snapshotPressed);
    if((size_t(snapshotPressed)<underlay.statusNodes.size()&&underlay.statusNodes[snapshotPressed])||
       depth<level||(depth==level&&snapshotPressed<underlay.cutoff))return;
  }
  if(!underlay.statusRoots.empty()){
    for(auto status:underlay.statusRoots){
      if(!visible(p,values,status)||!opacity(p,values,status))continue;
      const auto visibleBar=intersect(rect(p,values,status),clip(p,values,status));
      const uint16_t moving[]={underlay.roots[0],underlay.roots[1],underlay.roots[2],underlay.footer};
      for(auto node:moving){
        if(!visible(p,values,node)||!opacity(p,values,node))continue;
        const auto visibleItem=behaviorClip(node,intersect(rect(p,values,node),clip(p,values,node)));
        const auto overlap=intersect(visibleItem,visibleBar);
        if(overlap.width>0&&overlap.height>0)return;
      }
    }
  }
  const bool sameArea=area.x==underlay.area.x&&area.y==underlay.area.y&&
    area.width==underlay.area.width&&area.height==underlay.area.height;
  bool matching=underlay.pixels&&sameArea&&underlay.level==level&&underlay.key.size()==values.size();
  if(matching)for(uint16_t i=0;i<p.count;++i){
    if(underlay.prefixNodes[i]&&!sameSurfaceNode(underlay.key[i],values[i])){
      // Mutating unpainted content underneath mutually hidden hosts doesn't
      // invalidate the visible composited prefix.
      if(!visible(p,values,i)&&!visible(p,underlay.key,i))continue;
      matching=false;break;
    }
  }
  if(matching){underlay.frame=true;return;}
  if(!sameArea){underlay.pixels.reset();underlay.area=area;}
  if(!underlay.pixels)underlay.pixels.reset(static_cast<uint16_t*>(
      platform::allocateRetained(size_t(area.width)*area.height*sizeof(uint16_t))));
  underlay.key.clear();
  if(!underlay.pixels){++stats.homeDeckAllocationFailures;return;}
  if(!geometryPrepared){prepareFrameGeometry(p,values,rasterFrame.current.geometry);geometryPrepared=true;}
  const auto saved=renderOrder;
  renderOrder=PixelOrder::Wire;buildingSurface=underlay.building=true;underlay.level=level;
  const auto result=render(this,{area.x,area.y,area.width,area.height},underlay.pixels.get(),area.width);
  underlay.building=buildingSurface=false;renderOrder=saved;
  if(result!=Status::Ok)return;
  uint16_t *const pixels=underlay.pixels.get();
  const size_t count=size_t(area.width)*area.height;
  for(size_t i=0;i<count;++i)pixels[i]=rgb565_blend::fromWire(pixels[i]);
  underlay.key=values;
  ++underlay.revision;
  for(uint16_t i=0;i<p.count;++i){
    auto &state=underlay.key[i];
    state.text.owned.reset();
    if(!underlay.prefixNodes[i])state.image={};
  }
  underlay.frame=true;
}

bool homeUnderlayContains(const DirtyRect &area)const {
  const auto &underlay=homeUnderlay;
  return underlay.frame&&!buildingSurface&&modalBaseContains(underlay.area,{area.x,area.y,area.width,area.height});
}

void releaseHomeOverlayWorkingBuffers(){
  // The physical backend completes its reads synchronously. Leave persistent
  // per-app thumbnails with the switcher and return working PSRAM to apps.
  homeUnderlay.frame=false;
  homeDeckMotionComposed=false;
  homeUnderlay.pixels.reset();
  RetainedVector<State>{}.swap(homeUnderlay.key);
  for(auto &rows:homeThumbnailRows)rows=HomeThumbnailRows{};
  for(auto &sprite:homeDeckSprites)sprite=HomeDeckSprite{};
  homeDeckScratch.reset();homeDeckBackdrop.reset();
  homeDeckScratchPixels=homeDeckBackdropPixels=0;
  homeDeckBackdropRevision=UINT64_MAX;
}

bool isHomeOverlayBehavior(const BehaviorState &entry) const {return entry.desc.id==homeOverlayRoot;}
bool isHomeOverlayRoute(const char *path,RouteAction action) const {
  return homeOverlayRoute&&path&&(action==RouteAction::Push||action==RouteAction::Replace)&&!std::strcmp(homeOverlayRoute,path);
}
bool isHomeOverlaySwipe(const GestureBindingDesc &binding) const {
  return binding.edge==SwipeEdge::Bottom&&binding.direction==SwipeDirection::Up&&isHomeOverlayRoute(binding.route,binding.action);
}
BehaviorState *shownHomeOverlay() {
  if(!homeOverlayRoot||!project||history.back()!=project->initial)return nullptr;
  auto *entry=behavior(homeOverlayRoot);
  return entry&&entry->open?entry:nullptr;
}
bool acceptHomeOverlay(RouteAction action) {
  const auto *from=page().path;
  bool allowed=routeEvent(EventType::BeforeNavigate,from,homeOverlayRoute,action);
  if(allowed&&guard){guarding=true;allowed=guard(guardContext,from,homeOverlayRoute,action);guarding=false;}
  if(!allowed){routeEvent(EventType::NavigationCancel,from,homeOverlayRoute,action);pendingNavigation=false;}
  return allowed;
}
bool openHomeOverlay(RouteAction action,int32_t initialProgress=-1) {
  if(auto *shown=shownHomeOverlay()){
    if(shown->closing)resumeHomeOverlay(*shown);
    return true;
  }
  auto *entry=behavior(homeOverlayRoot);
  if(!entry||modalRoot()>=0)return false;
  const bool temporary=history.back()!=project->initial;
  // The transient Home host borrows one stack slot until dismissal.
  if(temporary&&history.size()>=64)return false;
  const bool nested=processing;processing=true;
  bool opened=false;
  if(acceptHomeOverlay(action)) {
    const char *source=page().path;
    stopHomeSwipeZoom();setHomeSwipeDesktop(0);
    cancel();softCancel();inertia.active=animation.active=false;
    homeOverlaySourcePath=source;homeOverlayTemporary=temporary;homeOverlayReturn=false;
    if(temporary)commitRoute(project->initial,RouteAction::Push,source,false);
    opened=startBehaviorState(*entry,initialProgress);
  }
  if(!nested)endProcessing();
  return opened;
}
void resumeHomeOverlay(BehaviorState &entry) {
  homeOverlayReturn=false;
  entry.closing=false;entry.running=true;entry.pending=true;
  entry.motionAxis.aim(1024);
}
bool catchClosingHomeOverlay(int32_t px,int32_t py) {
  auto *entry=shownHomeOverlay();
  if(!entry||!entry->closing)return false;
  const int root=find(homeOverlayRoot),target=hit(px,py);
  if(root<0||target<0||target==root||!descendant(target,root))return false;
  resumeHomeOverlay(*entry);
  return true;
}
void setHomeSwipeDesktop(int32_t offset) {
  if(homeSwipeDesktopOffset==offset||!homeOverlayDesktop||history.back()!=project->initial)return;
  const int node=find(homeOverlayDesktop);
  if(node<0)return;
  auto &entry=state()[node];
  if(!homeSwipeDesktopOffset)homeSwipeDesktopBase=entry.animationY;
  invalidateSubtree(node,true);
  entry.animationY=homeSwipeDesktopBase+offset;
  homeSwipeDesktopOffset=offset;
  invalidateSubtree(node,true);
}
int32_t homeSwipePauseDistance() const {
  return std::max<int32_t>(gesture->threshold,int32_t(page().height)*105/1000);
}
void startHomeSwipeZoom(bool back=false) {
  const uint16_t backgroundPage=back?history[history.size()-2]:project->initial;
  const auto &host=project->pages[backgroundPage];
  if(displayPolicy.monochrome||displayPolicy.slowRefresh||surfaces.size()<2||
     host.width!=page().width||host.height!=page().height)return;
  const bool workspace=&host==&page();
  if(workspace){
    const auto *panel=nice_gfx::detail::DisplayAccess::panel(display);
    if(!homeOverlayDesktop||!panel||!panel->supportsCachedDeckComposition()||find(homeOverlayDesktop)<0)return;
  }
  const Rect viewport=navigationViewport(page().path,host.path);
  if(viewport.width<=0||viewport.height<=0)return;
  Rect fromOpening{};
  if(transition.active){
    if((!openingHomeSwipeClaimed()&&!grabbingHomeWorkspace())||refresh->busy())return;
    fromOpening=displayedZoomWindow();
  }
  initializePage(backgroundPage);
  const auto &homeState=pages[backgroundPage];
  Rect target{};
  if(workspace){
    const int32_t inset=viewport.width/18;
    target={viewport.x+inset,viewport.y,viewport.width-2*inset,viewport.height*8/9};
  }else if(back){
    target=returnZoomAnchor(backgroundPage,page().path);
    if(target.width<=0||target.height<=0)
      target={viewport.x+viewport.width/12,viewport.y+viewport.height/2,1,1};
  }else{
    int32_t nearest=viewport.width;
    for(uint16_t image:homeUnderlay.images)if(image!=NoParent){
      const auto art=layoutRect(host,homeState,image);
      const int32_t distance=abs(2*(art.x-viewport.x)+art.width-viewport.width);
      if(distance<nearest){target=art;nearest=distance;}
    }
    homeSwipeOverlayOffset=viewport.height/38;
    if(target.width>0&&target.height>0)target.y+=homeSwipeOverlayOffset;
    else target={viewport.x+viewport.width*2/9,viewport.y+viewport.height*7/36,
                 viewport.width*5/9,viewport.height*5/9};
  }
  target=intersect(target,viewport);
  if(target.width<=0||target.height<=0)return;
  nextTransitionEpoch();
  transition.viewport=viewport;transition.zoomStart=target;transition.zoomFull=fromOpening;
  transition.from=&page();transition.outgoing=state();transition.outgoingMotions=pageMotions[history.back()];
  transition.phase=TransitionPhase::Paired;transition.config={TransitionEffect::ZoomIn,AnimationEasing::Linear,140};
  transition.background=host.background;
  homeSwipeBackdrop=backgroundPage;
  transition.zoomClosing=transition.homeSwipe=transition.active=true;
  homeSwipeWorkspaceZoom=workspace;
  transition.pending=false;transition.sample={0,0,0,0,255,true};
  homeSwipeRestoring=false;
  inertia.active=animation.active=false;
}
void setHomeSwipeOpacity(uint8_t opacity) {
  if(opacity==transition.sample.opacity)return;
  const Rect viewport=transitionViewport();
  const auto damage=transition.zoomBackdropPresented?
    zoomWindowRect(viewport,std::max(opacity,transition.zoomPresentedOpacity)):viewport;
  transition.sample.opacity=opacity;
  invalidateMotion(damage);
  if(transition.zoomBackdropPresented&&transition.zoomFull.width)
    invalidateMotion(zoomWindowRect(viewport,std::min(opacity,transition.zoomPresentedOpacity)));
}
void stopHomeSwipeZoom() {
  if(!transition.homeSwipe)return;
  transition.homeSwipe=transition.active=false;
  homeSwipeWorkspaceZoom=false;
  transition.from=nullptr;transition.outgoing.clear();transition.outgoingMotions.clear();
  homeSwipeRestoring=false;
}
void advanceHomeSwipeFinish(uint32_t now) {
  constexpr uint32_t restoreMs=90;
  if(homeSwipeDesktopRestore){
    const uint32_t elapsed=uint32_t(now-homeSwipeDesktopRestoreAt);
    const uint32_t progress=animation_detail::easeQ10(std::min(elapsed,restoreMs)*1024/restoreMs,AnimationEasing::EaseOut);
    setHomeSwipeDesktop(homeSwipeDesktopRestore*int32_t(1024-progress)/1024);
    if(elapsed>=restoreMs)homeSwipeDesktopRestore=0;
  }
  if(homeSwipeFinish!=HomeSwipeFinish::None&&!refresh->busy()){
    const auto end=homeSwipeFinish;homeSwipeFinish=HomeSwipeFinish::None;
    if(end==HomeSwipeFinish::Overview){
      int32_t initial=-1;
      if(transition.homeSwipe&&!homeSwipeWorkspaceZoom){
        const int root=find(homeOverlayRoot);
        const auto &home=project->pages[project->initial];
        int32_t top=0;
        if(root>=0)top=layoutRect(home,pages[project->initial],root).y;
        else for(uint16_t i=0;i<home.count;++i)if(home.nodes[i].id==homeOverlayRoot){top=layoutRect(home,pages[project->initial],i).y;break;}
        initial=1024-homeSwipeOverlayOffset*1024/std::max<int32_t>(1,home.height-top);
      }
      if(openHomeOverlay(homeSwipeOverviewAction,initial))return;
    }
    if((end==HomeSwipeFinish::Home&&!homeSwipeWorkspaceZoom)||end==HomeSwipeFinish::Back){
      if(transition.homeSwipe){
        // The lift can carry one last coordinate that never reached the LCD.
        // When no follow frame was shown, retain the pose it grabbed.
        homeSwipeCloseFrom=transition.zoomPosePresented?displayedZoomWindow():
          transition.zoomFull.width?transition.zoomFull:transitionViewport();
        stopHomeSwipeZoom();refresh->invalidateAll();
      }
      homeSwipeDesktopRestore=homeSwipeDesktopOffset;homeSwipeDesktopRestoreAt=now;
      queueNavigation(nullptr,end==HomeSwipeFinish::Back?RouteAction::Back:RouteAction::Home);
      return;
    }
    if(transition.homeSwipe){
      if(transition.zoomFull.width){
        transition.zoomStart=displayedZoomWindow();transition.zoomFull={};
        transition.zoomBackdropPresented=false;transition.sample.opacity=0;
      }
      if(transition.sample.opacity==255){stopHomeSwipeZoom();refresh->invalidateAll();}
      else {homeSwipeRestoring=true;homeSwipeRestoreOpacity=transition.sample.opacity;transition.started=now;}
    }else {homeSwipeDesktopRestore=homeSwipeDesktopOffset;homeSwipeDesktopRestoreAt=now;}
  }
  if(!homeSwipeRestoring||grabbingHomeWorkspace())return;
  const uint32_t elapsed=uint32_t(now-transition.started);
  if(elapsed<restoreMs){
    const uint32_t progress=animation_detail::easeQ10(elapsed*1024/restoreMs,AnimationEasing::EaseOut);
    setHomeSwipeOpacity(uint8_t(homeSwipeRestoreOpacity+(255-homeSwipeRestoreOpacity)*progress/1024));
  }else if(!refresh->busy()){
    stopHomeSwipeZoom();refresh->invalidateAll();
  }
}
bool openingHomeSwipeClaimed() const {
  return appZoomContact==AppZoomContact::SystemEdge&&
    (homeOverlayGesture==HomeOverlayGesture::Open||homeOverlayGesture==HomeOverlayGesture::BackGrab)&&pairedAppZoom();
}
bool grabbingHomeWorkspace() const {
  return homeSwipeWorkspaceZoom&&homeSwipeRestoring&&appZoomContact==AppZoomContact::SystemEdge&&
    homeOverlayGesture==HomeOverlayGesture::Open;
}
void advanceOpeningHomeSwipe() {
  if((!openingHomeSwipeClaimed()&&!grabbingHomeWorkspace())||refresh->busy())return;
  startHomeSwipeZoom(homeOverlayGesture==HomeOverlayGesture::BackGrab);
  if(transition.homeSwipe)updateHomeOverlayGesture(x-startX,y-startY,lastAt);
}
bool beginOpeningBackSwipe(const GestureBindingDesc &binding) {
  if(appZoomContact!=AppZoomContact::SystemEdge||!canRetargetAppZoom(nullptr,RouteAction::Back)||
     binding.edge!=SwipeEdge::Left||binding.action!=RouteAction::Back)return false;
  homeOverlayGesture=HomeOverlayGesture::BackGrab;
  startHomeSwipeZoom(true);
  return true;
}
bool dismissHomeOverlay(bool returnToSource) {
  auto *entry=shownHomeOverlay();if(!entry)return false;
  homeOverlayReturn=returnToSource;
  const bool nested=processing;processing=true;
  const bool closed=finishBehaviorState(*entry,true);
  if(!nested)endProcessing();
  return closed;
}
void finishHomeOverlayHost(const BehaviorState &entry) {
  if(!isHomeOverlayBehavior(entry)||entry.open)return;
  releaseHomeOverlayWorkingBuffers();
  const bool temporary=homeOverlayTemporary,returnToSource=homeOverlayReturn;
  homeOverlayTemporary=homeOverlayReturn=false;
  homeOverlaySourcePath=nullptr;
  if(temporary&&history.size()>1){
    if(returnToSource&&!pendingNavigation)queueNavigation(nullptr,RouteAction::Back,nullptr,true);
    else history.assign(1,project->initial);
  }
}
bool beginHomeOverlayGesture(const GestureBindingDesc &binding) {
  if(!isHomeOverlaySwipe(binding))return false;
  if(shownHomeOverlay())return true;
  homeOverlayGesture=HomeOverlayGesture::Open;
  if(homeOverlayAndroid){
    homeOverlayPauseArmed=false;
    homeSwipeDesktopRestore=0;homeSwipeDesktopFrom=homeSwipeDesktopOffset;
    startHomeSwipeZoom();
    return true;
  }
  // On an app screen, do not touch the active route before recognition commits.
  if(history.back()!=project->initial||binding.interaction!=GestureInteraction::Follow)return true;
  auto *entry=behavior(homeOverlayRoot);
  if(!entry||!behaviorAnimated(*entry))return true;
  if(!acceptHomeOverlay(binding.action)||!down){homeOverlayGesture=HomeOverlayGesture::None;return true;}
  homeOverlaySourcePath=page().path;
  if(startBehaviorState(*entry)) {
    entry->motionAxis.snap(0);entry->dragging=true;entry->pending=false;updateBehaviorVisual(*entry);
    contactModal=modalRoot();
  }
  return true;
}
const GestureBindingDesc *homeOverlayBottomBinding() const {
  const auto *binding=swipeBinding(SwipeDirection::Up,true);
  return binding&&isHomeOverlaySwipe(*binding)?binding:nullptr;
}
void captureHomeOverlayClose(int32_t dx,int32_t dy) {
  if(drag!=Drag::None||!shownHomeOverlay())return;
  if(dy<=-8&&int64_t(-dy)*100>int64_t((std::abs)(dx))*125){
    if(const auto *binding=homeOverlayBottomBinding()){gesture=binding;homeOverlayGesture=HomeOverlayGesture::Home;}
  }else if(dx>=8&&int64_t(dx)*100>int64_t((std::abs)(dy))*125){
    const auto *binding=swipeBinding(SwipeDirection::Right,true);
    if(binding&&binding->action==RouteAction::Back){gesture=binding;homeOverlayGesture=HomeOverlayGesture::Back;}
  }
  if(homeOverlayGesture!=HomeOverlayGesture::None){drag=Drag::Gesture;cancelTarget();}
}
void updateHomeOverlayGesture(int32_t dx,int32_t dy,uint32_t now) {
  if(homeOverlayGesture==HomeOverlayGesture::BackGrab){
    if(transition.homeSwipe){
      const int32_t travel=std::max<int32_t>(1,page().width/3);
      const int32_t progress=int64_t(dx)*100>int64_t(abs(dy))*125?clamp32(dx-8,0,travel):0;
      setHomeSwipeOpacity(uint8_t(255-progress*255/travel));
    }
    return;
  }
  if(homeOverlayAndroid&&homeOverlayGesture==HomeOverlayGesture::Open){
    if(homeSwipeFinish==HomeSwipeFinish::Overview)return;
    const int32_t minimum=homeSwipePauseDistance();
    const bool vertical=int64_t(-dy)*100>int64_t(abs(dx))*125;
    const int32_t lift=vertical?std::max<int32_t>(0,-dy-8):0;
    if(transition.homeSwipe){
      const int32_t distance=std::max<int32_t>(1,minimum-8);
      const int32_t progress=std::min(lift,distance)*235/distance+
        std::min(std::max<int32_t>(0,lift-distance),distance*2)*20/(distance*2);
      setHomeSwipeOpacity(uint8_t(255-progress));
    }else if(!displayPolicy.slowRefresh)setHomeSwipeDesktop(std::max(homeSwipeDesktopFrom-lift/2,-int32_t(page().height)/8));
    if(-dy<minimum||!vertical){
      homeOverlayPauseArmed=false;
      return;
    }
    constexpr int32_t slop=6;
    if(!homeOverlayPauseArmed||abs(x-homeOverlayPauseX)>slop||abs(y-homeOverlayPauseY)>slop){
      homeOverlayPauseArmed=true;
      homeOverlayPauseX=x;homeOverlayPauseY=y;homeOverlayPauseSince=now;
    }
    return;
  }
  auto *entry=shownHomeOverlay();
  if(homeOverlayGesture!=HomeOverlayGesture::Open||!entry||!entry->dragging)return;
  const int32_t travel=std::max<int32_t>(1,page().height-entry->full.y);
  const int32_t position=clamp32(int32_t(-int64_t(dy)*1024/travel),0,1024);
  if(position!=entry->motionAxis.pixels()){entry->motionAxis.snap(position);updateBehaviorVisual(*entry);}
}
void advanceHomeOverlayPause(uint32_t now) {
  constexpr uint32_t holdMs=140;
  if(!homeOverlayPauseArmed||homeOverlayContactUncertain||!down||homeOverlayGesture!=HomeOverlayGesture::Open||
     uint32_t(now-homeOverlayPauseSince)<holdMs)return;
  homeOverlayPauseArmed=false;
  homeSwipeOverviewAction=gesture->action;
  homeSwipeFinish=HomeSwipeFinish::Overview;
  advanceHomeSwipeFinish(now);
}
void releaseHomeOverlayGesture(bool commit) {
  const auto mode=homeOverlayGesture;homeOverlayGesture=HomeOverlayGesture::None;
  homeOverlayPauseArmed=false;
  auto *entry=shownHomeOverlay();
  if(mode==HomeOverlayGesture::BackGrab){
    commit=commit&&int64_t(x-startX)*100>int64_t(abs(y-startY))*125;
    if(transition.homeSwipe||commit)homeSwipeFinish=commit?HomeSwipeFinish::Back:HomeSwipeFinish::Restore;
    return;
  }
  if(mode==HomeOverlayGesture::Home||mode==HomeOverlayGesture::Back){if(commit)dismissHomeOverlay(mode==HomeOverlayGesture::Back);return;}
  if(mode!=HomeOverlayGesture::Open)return;
  if(homeOverlayAndroid){
    if(homeSwipeFinish==HomeSwipeFinish::Overview)return;
    commit=commit&&int64_t(startY-y)*100>int64_t(abs(x-startX))*125;
    if(transition.homeSwipe||homeSwipeDesktopOffset){homeSwipeFinish=commit?HomeSwipeFinish::Home:HomeSwipeFinish::Restore;return;}
    if(commit)queueNavigation(nullptr,RouteAction::Home);
    return;
  }
  if(!entry){if(commit&&gesture)queueNavigation(gesture->route,gesture->action);return;}
  if(!commit){dismissHomeOverlay(false);routeEvent(EventType::NavigationCancel,page().path,homeOverlayRoute,RouteAction::Push);return;}
  if(entry->dragging){entry->dragging=false;entry->motionAxis.aim(1024);entry->pending=true;}
}
bool releaseInactivePage(uint16_t index,bool allowBorrowedHistory) {
  const auto *target=&project->pages[index];
  if(history.back()==index||transition.from==target||(transition.active&&transition.destination==index)||
     (groupMotion.active&&groupMotion.destination==index)||
     (refresh->busy()&&(rasterFrame.current.page==target||rasterFrame.preview.page==target)))return false;
  if(std::find(history.begin(),history.end(),index)!=history.end()){
    if(!allowBorrowedHistory||!homeOverlayTemporary||index==project->initial)return false;
    if(homeOverlaySourcePath==target->path){
      history.assign(1,project->initial);
      homeOverlayTemporary=homeOverlayReturn=false;
      homeOverlaySourcePath=page().path;
    }else history.erase(std::remove(history.begin(),history.end(),index),history.end());
  }
  surfacePrewarm.erase(std::remove(surfacePrewarm.begin(),surfacePrewarm.end(),int(index)),surfacePrewarm.end());
  clearSurfacePage(target,true);
  jpegCache.releasePage(index);
#if NICE_GFX_UI_NATIVE_CACHE_REPAIR && NICE_GFX_UI_NATIVE_PREFIX_CACHE && NICE_GFX_UI_ROI_PREFIX_BOOTSTRAP
  clearNativeRoiPrefixes(target);
#endif
#if NICE_GFX_UI_TEXT_LAYOUT_MEMO
  clearTextLayoutMemoPage(target);
#endif
  RetainedVector<State>().swap(pages[index]);std::vector<MotionRuntime>().swap(pageMotions[index]);pageFocus[index]=0;
  if(index<routeLaunchTriggers.size())routeLaunchTriggers[index]=0;
  return true;
}
