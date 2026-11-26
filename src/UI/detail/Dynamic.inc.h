// Included by GFX_UI.cpp after View::Impl, inside nice_gfx::htmlui.
// These APIs update retained native state; they never parse HTML or CSS.
namespace {
#ifndef NICE_GFX_UI_SOLID_TRANSLATION_DAMAGE
#define NICE_GFX_UI_SOLID_TRANSLATION_DAMAGE 0
#endif

bool sameDynamicRect(Rect a,Rect b) {
  return a.x==b.x&&a.y==b.y&&a.width==b.width&&a.height==b.height;
}
bool validDynamicRect(Rect r) {
  return r.width>=0&&r.height>=0&&r.x>=-32768&&r.y>=-32768&&
    int64_t(r.x)+r.width<=32767&&int64_t(r.y)+r.height<=32767;
}
bool sameDynamicStyle(const Style &a,const Style &b) {
  return a.background==b.background&&a.color==b.color&&a.borderColor==b.borderColor&&
    a.trackColor==b.trackColor&&a.fillColor==b.fillColor&&a.thumbColor==b.thumbColor&&
    a.pressedColor==b.pressedColor&&a.disabledColor==b.disabledColor&&
    a.borderWidth==b.borderWidth&&a.radius==b.radius&&a.fontSize==b.fontSize&&a.textAlign==b.textAlign&&
    a.paddingTop==b.paddingTop&&a.paddingRight==b.paddingRight&&a.paddingBottom==b.paddingBottom&&a.paddingLeft==b.paddingLeft&&
    a.trackRadius==b.trackRadius&&a.trackSize==b.trackSize&&a.thumbWidth==b.thumbWidth&&a.thumbHeight==b.thumbHeight&&a.thumbRadius==b.thumbRadius&&
    a.font==b.font&&a.gradient==b.gradient;
}
template<class Runtime> bool dynamicDescendant(const Runtime &s,int child,int ancestor) {
  for(int node=child;node>=0;node=s.parent(node))if(node==ancestor)return true;
  return false;
}
template<class Runtime> bool validDynamicBounds(Runtime &s,int index,Rect r) {
  if(!validDynamicRect(r))return false;
  const auto &page=s.page();const auto &state=s.state();const Rect old=s.layoutRect(page,state,index);
  // A pager owns an authored page stride. Runtime resizing would also require
  // rebuilding every direct page's geometry, so this API only moves pagers.
  if(page.nodes[index].kind==Kind::Pager&&(r.width!=old.width||r.height!=old.height))return false;
  const int parent=s.parent(index);
  if(parent>=0&&page.nodes[parent].kind==Kind::Pager&&!sameDynamicRect(r,old))return false;
  if(!validGradient(s.styleFor(page,state,index).gradient,r))return false;
  const int64_t dx=int64_t(r.x)-old.x,dy=int64_t(r.y)-old.y;
  const bool ranged=s.prepareSubtreeRanges()&&s.subtreeEnds[index]!=NoParent;
  const uint16_t end=ranged?s.subtreeEnds[index]:page.count;
  for(uint16_t child=uint16_t(index+1);child<end;++child)if(ranged||dynamicDescendant(s,child,index)) {
    const Rect next=s.layoutRect(page,state,child);
    if(int64_t(next.x)+dx < -32768||int64_t(next.y)+dy < -32768||
       int64_t(next.x)+dx+next.width>32767||int64_t(next.y)+dy+next.height>32767)return false;
  }
  return true;
}
template<class Runtime> bool validDynamicStyle(const Runtime &s,int index,const Style &style) {
  const auto &page=s.page();const auto &node=page.nodes[index];const Rect rect=s.layoutRect(page,s.state(),index);
  if(style.fontSize>7||style.textAlign>2||!validGradient(style.gradient,rect))return false;
  if(hasText(node.kind)&&(!style.font||!style.fontSize))return false;
  if(style.font&&style.font!=s.styleFor(page,s.state(),index).font&&!validFont(*style.font))return false;
  if(node.kind==Kind::Pager&&!sameDynamicRect(contentBox(rect,style),contentBox(rect,s.styleFor(page,s.state(),index))))return false;
  return true;
}
template<class Runtime> std::shared_ptr<DynamicNode> nextDynamicNode(const Runtime &s,int index) {
  const auto &current=s.state()[index].dynamic;
  return current?std::make_shared<DynamicNode>(*current):std::make_shared<DynamicNode>();
}
struct TranslationDamage {
  static constexpr size_t MaxLeaves=4;
  Rect areas[4+MaxLeaves]{};
  size_t count=0;
};

#if NICE_GFX_UI_SOLID_TRANSLATION_DAMAGE
Rect horizontalDamageBounds(Rect bounds,int32_t dx) {
  const int32_t distance=std::abs(dx);
  return {bounds.x+std::min<int32_t>(0,dx),bounds.y,bounds.width+distance,bounds.height};
}

void appendTranslationInk(TranslationDamage &plan,size_t firstInk,Rect damage) {
  // Portrait transfer synchronizes physical rows, which correspond to X
  // here. Share their transport when nearby ink touches the same columns.
  for(size_t i=firstInk;i<plan.count;++i) {
    const Rect old=plan.areas[i];
    const int32_t left=std::min(old.x,damage.x),right=std::max(old.x+old.width,damage.x+damage.width);
    const int32_t shared=old.width+damage.width-(right-left);
    if(shared*2<std::min(old.width,damage.width))continue;
    const int32_t top=std::min(old.y,damage.y),bottom=std::max(old.y+old.height,damage.y+damage.height);
    const uint64_t separate=uint64_t(old.width)*old.height+uint64_t(damage.width)*damage.height;
    if(uint64_t(right-left)*(bottom-top)>separate*3)continue;
    plan.areas[i]={left,top,right-left,bottom-top};
    return;
  }
  plan.areas[plan.count++]=damage;
}

template<class Runtime,class Value>
Rect translationTextInk(Runtime &s,const NodeDesc &node,const Value &value,const Style &style,Rect bounds) {
  constexpr uint16_t transparent=Transparent|ActiveTransparent|DisabledTransparent;
  if((value.flags&transparent)!=transparent||style.borderWidth||!style.font)return bounds;
  const Rect box=s.textBox(bounds,node,style);
  const char *text=value.text.c_str();
  const size_t length=std::strlen(text);
  if(!length||box.width<=0||box.height<=0)return {0,0,0,0};
  if(length>128)return bounds;

  // NICE_GFX::drawChar paints to the right of its origin. A fallback may
  // consume a square line-height cell and a compact glyph can overhang its
  // advance. Bound both without examining the pixel data or changing layout.
  const int32_t glyphWidth=std::max(style.font->width,style.font->height)*style.fontSize;
  int32_t width=0,inkRight=0;
  for(size_t offset=0;offset<length;) {
    const auto glyph=s.nextCode(text,offset,length);
    if(glyph<32||glyph==127)return bounds;
    inkRight=std::max(inkRight,width+glyphWidth);
    width+=nice_gfx::detail::monoAdvance(*style.font,glyph)*style.fontSize;
    if(width>box.width)return bounds; // Wrapped text uses the ordinary box.
  }
  const int32_t spare=box.width-width;
  const int32_t align=style.textAlign==1?spare/2:style.textAlign==2?spare:0;
  return {box.x+align,box.y,std::min(box.width-align,inkRight),
          std::min<int32_t>(box.height,style.font->height*style.fontSize)};
}

template<class Runtime>
bool planTranslationDamage(Runtime &s,int index,Rect before,Rect after,TranslationDamage &plan) {
  const int32_t dx=after.x-before.x;
  if(!dx||before.y!=after.y||before.width!=after.width||before.height!=after.height||
     before.width<=0||before.height<=0||std::abs(dx)>before.width/4||
     s.displayPolicy.monochrome||s.displayPolicy.slowRefresh||s.refresh->busy()||
     s.transition.active||s.groupMotion.active||s.backPrepared||s.backAnimation.active||
     s.softInput.visible||s.keyInput||s.focusStyleCount||s.menuMotionConfigured||
     s.systemChromeDragging||!s.behaviorVisuals.empty())return false;
  const auto &page=s.page();const auto &state=s.state();
  const auto ordinary=[&](int node) {
    const auto &value=state[node];const auto &desc=page.nodes[node];
    return value.kind==desc.kind&&value.parent==desc.parent&&!(value.flags&Disabled)&&
      !value.animating&&!value.animationPending&&!value.animationX&&!value.animationY&&value.opacity==255&&
      !desc.motion&&!desc.instrument&&!value.instrument&&!s.viewportOverlayRoot(page,node)&&
      !s.componentFor(node)&&node!=s.activeControl;
  };
  if(!s.visible(page,state,index))return false;
  for(int node=index;node>=0;node=s.parent(node))
    if(state[node].kind!=Kind::Container||!ordinary(node))return false;
  const auto &style=s.styleFor(page,state,index);
  if((state[index].flags&Transparent)||style.gradient)return false;

  // Across non-corner columns, every fill and border row is invariant under
  // horizontal translation. Retain only the intersection of those columns
  // before and after the move; siblings may overlap either card.
  const int32_t margin=std::max<int32_t>(style.radius,style.borderWidth)+1;
  const Rect clip=s.clip(page,state,index);
  const Rect area=intersect(horizontalDamageBounds(before,dx),clip);
  const Rect common=intersect({std::max(before.x,after.x)+margin,before.y,
                              before.width-2*margin-std::abs(dx),before.height},area);
  if(common.width<=0||common.height<=0)return false;
  plan.count=size_t(raster_occlusion::strips(area,common,plan.areas));
  const size_t firstInk=plan.count;
  // Subtree ranges intentionally reject all dynamic bounds overrides. Read
  // the retained parent links directly, so a previous translate can be live.
  size_t leaves=0;
  for(uint16_t node=0;node<page.count;++node) {
    const auto &value=state[node];const auto &desc=page.nodes[node];
    if(value.parent!=index) {
      if(value.parent!=NoParent&&state[value.parent].parent==index)return false;
      continue;
    }
    if(node<=index||++leaves>TranslationDamage::MaxLeaves||!ordinary(node)||value.dynamic||
       (value.kind!=Kind::Icon&&value.kind!=Kind::Text&&value.kind!=Kind::Label))return false;
    if(!s.visible(page,state,node))continue;
    const Rect bounds=s.rect(node);
    if(!sameDynamicRect(intersect(before,bounds),bounds))return false;
    const Rect ink=value.kind==Kind::Icon?bounds:translationTextInk(s,desc,value,s.styleFor(page,state,node),bounds);
    if(ink.width<=0||ink.height<=0)continue;
    const Rect damage=intersect(horizontalDamageBounds(ink,dx),clip);
    if(damage.width>0&&damage.height>0)appendTranslationInk(plan,firstInk,damage);
  }
  uint64_t pixels=0;
  for(size_t i=0;i<plan.count;++i)pixels+=uint64_t(plan.areas[i].width)*plan.areas[i].height;
  return pixels*3<=uint64_t(area.width)*area.height*2;
}
#endif

template<class Runtime> void finishDynamicMutation(View &view,Runtime &s,int index,const TranslationDamage *translation=nullptr) {
  // Extent changes can clamp an ancestor scroll even when the edited child is
  // currently off screen. Unrelated gestures retain their current position.
  bool cancelPointer=s.backAnimation.active;
  for(int candidate:{s.target,s.activeControl,s.owner})if(candidate>=0&&dynamicDescendant(s,candidate,index))cancelPointer=true;
  s.ensureTickNodes();
  for(uint16_t i:s.scrollNodes) {
    if(!dynamicDescendant(s,i,index)&&!dynamicDescendant(s,index,i))continue;
    const int32_t oldX=s.state()[i].scrollX,oldY=s.state()[i].scrollY;
    s.scroll(i,s.state()[i].scrollX,s.state()[i].scrollY,false);
    if(oldX!=s.state()[i].scrollX||oldY!=s.state()[i].scrollY) {
      if(s.animation.node==i)s.animation.active=false;if(s.inertia.node==i)s.inertia.active=false;
      for(int candidate:{s.target,s.activeControl,s.owner})if(candidate>=0&&dynamicDescendant(s,candidate,i))cancelPointer=true;
    }
  }
  if(translation){
    s.surfaceWarmPending=!s.surfaces.empty();++s.surfaceMutationEpoch;
    for(size_t i=0;i<translation->count;++i)s.invalidatePageRect(translation->areas[i]);
  }else s.invalidateSubtree(index);
  // Geometry/style may invalidate grab offsets, drag ownership or input hits.
  // Cancel after committing so callbacks see the new state; processing defers
  // navigation until this whole mutation has completed.
  if(cancelPointer&&(s.down||s.backAnimation.active))view.pointerCancel();
}
template<class Runtime> void commitDynamicNode(View &view,Runtime &s,int index,const std::shared_ptr<DynamicNode> &next,
                                               const TranslationDamage *translation=nullptr) {
  const bool nested=s.processing;s.processing=true;
  if(!translation)s.invalidateSubtree(index);
  s.state()[index].dynamic=next->boundsOverride||next->styleOverride?next:std::shared_ptr<const DynamicNode>();
  s.dynamicChanged(index);finishDynamicMutation(view,s,index,translation);
  if(!nested)s.endProcessing();
}
}

Rect View::layoutBounds(Id id) const {
  const auto &s=*impl_;const int index=s.find(id);
  return index<0?Rect{0,0,0,0}:s.layoutRect(s.page(),s.state(),index);
}
Style View::style(Id id) const {
  const auto &s=*impl_;const int index=s.find(id);
  return index<0?Style{}:s.styleFor(s.page(),s.state(),index);
}
bool View::setBounds(Id id,Rect rect) {
  auto &s=*impl_;const int index=s.find(id);if(index<0||!validDynamicBounds(s,index,rect))return false;
  const auto &node=s.page().nodes[index];const Rect current=s.layoutRect(s.page(),s.state(),index);
  if(sameDynamicRect(current,rect))return true;
  auto next=nextDynamicNode(s,index);
  next->offsetX+=(rect.x-current.x);next->offsetY+=(rect.y-current.y);
  next->width=rect.width;next->height=rect.height;
  next->boundsOverride=next->offsetX||next->offsetY||rect.width!=node.rect.width||rect.height!=node.rect.height;
#if NICE_GFX_UI_SOLID_TRANSLATION_DAMAGE
  TranslationDamage translation;
  if(planTranslationDamage(s,index,current,rect,translation)){
    commitDynamicNode(*this,s,index,next,&translation);return true;
  }
#endif
  commitDynamicNode(*this,s,index,next);return true;
}
bool View::setBounds(Id id,Rect bounds,const BoundsUpdate *children,size_t count) {
  if(!count)return setBounds(id,bounds);
  if(!children||count>2)return false;
  auto &s=*impl_;const int root=s.find(id);
  if(root<0||s.page().nodes[root].kind!=Kind::Container||!validDynamicBounds(s,root,bounds))return false;
  const auto &page=s.page();auto &values=s.state();
  int nodes[3]={root,-1,-1};
  for(size_t i=0;i<count;++i){
    const int node=s.find(children[i].id);
    if(node<0||node==nodes[1]||s.parent(node)!=root||s.viewportOverlayRoot(page,node)||
       !validDynamicBounds(s,node,children[i].bounds))return false;
    nodes[i+1]=node;
  }
  const Rect current=s.layoutRect(page,values,root);
  const int32_t dx=bounds.x-current.x,dy=bounds.y-current.y;
  std::shared_ptr<DynamicNode> changes[3];
  bool changed=false;
  for(size_t i=0;i<=count;++i){
    const int node=nodes[i];
    const Rect target=i?children[i-1].bounds:bounds;
    Rect previous=i?s.layoutRect(page,values,node):current;
    if(i){previous.x+=dx;previous.y+=dy;}
    if(sameDynamicRect(previous,target))continue;
    auto next=nextDynamicNode(s,node);
    next->offsetX+=target.x-previous.x;next->offsetY+=target.y-previous.y;
    next->width=target.width;next->height=target.height;
    next->boundsOverride=next->offsetX||next->offsetY||target.width!=page.nodes[node].rect.width||target.height!=page.nodes[node].rect.height;
    changes[i]=std::move(next);changed=true;
  }
  if(!changed)return true;
  const bool nested=s.processing;s.processing=true;
  if(changes[0])s.invalidateSubtree(root);
  else for(size_t i=1;i<=count;++i)if(changes[i])s.invalidateSubtree(nodes[i]);
  for(size_t i=0;i<=count;++i){
    const auto &next=changes[i];if(!next)continue;
    values[nodes[i]].dynamic=next->boundsOverride||next->styleOverride?next:std::shared_ptr<const DynamicNode>();
    s.dynamicChanged(nodes[i]);
  }
  if(changes[0])finishDynamicMutation(*this,s,root);
  else for(size_t i=1;i<=count;++i)if(changes[i])finishDynamicMutation(*this,s,nodes[i]);
  if(!nested)s.endProcessing();
  return true;
}
bool View::resetBounds(Id id) {
  auto &s=*impl_;const int index=s.find(id);if(index<0)return false;
  const auto &current=s.state()[index].dynamic;if(!current||!current->boundsOverride)return true;
  Rect restored=s.layoutRect(s.page(),s.state(),index);restored.x-=current->offsetX;restored.y-=current->offsetY;
  restored.width=s.page().nodes[index].rect.width;restored.height=s.page().nodes[index].rect.height;
  if(!validDynamicBounds(s,index,restored))return false;
  auto next=nextDynamicNode(s,index);next->boundsOverride=false;next->offsetX=next->offsetY=0;
  commitDynamicNode(*this,s,index,next);return true;
}
bool View::setStyle(Id id,const Style &style) {
  auto &s=*impl_;const int index=s.find(id);if(index<0||!validDynamicStyle(s,index,style))return false;
  if(sameDynamicStyle(s.styleFor(s.page(),s.state(),index),style))return true;
  auto next=nextDynamicNode(s,index);next->style=style;next->styleOverride=!sameDynamicStyle(s.page().nodes[index].style,style);
  commitDynamicNode(*this,s,index,next);return true;
}
bool View::resetStyle(Id id) {
  auto &s=*impl_;const int index=s.find(id);if(index<0)return false;
  const auto &current=s.state()[index].dynamic;if(!current||!current->styleOverride)return true;
  const Style &restored=s.page().nodes[index].style;if(!validDynamicStyle(s,index,restored))return false;
  auto next=nextDynamicNode(s,index);next->styleOverride=false;commitDynamicNode(*this,s,index,next);return true;
}
bool View::beginUpdate() { if(impl_->updateDepth==UINT16_MAX)return false;++impl_->updateDepth;return true; }
bool View::endUpdate() { if(!impl_->updateDepth)return false;--impl_->updateDepth;return true; }

bool View::layoutChildren(Id id,LayoutAxis axis,int32_t gap,bool resizeContainer) {
  auto &s=*impl_;const int index=s.find(id);
  if(index<0||gap<0||(axis!=LayoutAxis::Horizontal&&axis!=LayoutAxis::Vertical))return false;
  const auto &page=s.page();const Kind kind=page.nodes[index].kind;
  if(kind!=Kind::Container&&kind!=Kind::Scroll)return false;
  const bool horizontal=axis==LayoutAxis::Horizontal;
  const Rect parent=s.layoutRect(page,s.state(),index);const Style skin=s.styleFor(page,s.state(),index);const Rect content=contentBox(parent,skin);
  std::vector<std::pair<int,std::shared_ptr<DynamicNode>>> changes;size_t visibleCount=0;int64_t cursor=horizontal?content.x:content.y;
  for(uint16_t i=uint16_t(index+1);i<page.count;++i) {
    if(page.nodes[i].parent!=index||(s.state()[i].flags&Hidden))continue;
    const Rect current=s.layoutRect(page,s.state(),i);Rect child=current;
    if(cursor>32767)return false;
    child.x=horizontal?int32_t(cursor):content.x;child.y=horizontal?content.y:int32_t(cursor);
    if(!validDynamicBounds(s,i,child))return false;
    if(!sameDynamicRect(child,current)) {
      auto next=nextDynamicNode(s,i);next->offsetX+=child.x-current.x;next->offsetY+=child.y-current.y;next->width=child.width;next->height=child.height;
      next->boundsOverride=next->offsetX||next->offsetY||child.width!=page.nodes[i].rect.width||child.height!=page.nodes[i].rect.height;
      changes.push_back({i,next});
    }
    ++visibleCount;cursor+=(horizontal?child.width:child.height)+int64_t(gap);
  }
  Rect resized=parent;
  if(resizeContainer) {
    const int64_t used=!visibleCount?0:cursor-(horizontal?content.x:content.y)-gap;
    const int64_t size=used+2*skin.borderWidth+(horizontal?int64_t(skin.paddingLeft)+skin.paddingRight:int64_t(skin.paddingTop)+skin.paddingBottom);
    if(size>65535)return false;
    if(horizontal)resized.width=int32_t(size);else resized.height=int32_t(size);
    if(!validDynamicBounds(s,index,resized))return false;
  }
  // Reject the entire layout before mutating anything; a batch prevents an
  // intermediate layout from starting a render, even inside event callbacks.
  if(resizeContainer&&!sameDynamicRect(parent,resized)) {
    auto next=nextDynamicNode(s,index);next->width=resized.width;next->height=resized.height;
    next->boundsOverride=next->offsetX||next->offsetY||resized.width!=page.nodes[index].rect.width||resized.height!=page.nodes[index].rect.height;
    changes.push_back({index,next});
  }
  if(changes.empty())return true;
  if(!beginUpdate())return false;
  const bool nested=s.processing;s.processing=true;s.invalidateSubtree(index);
  for(const auto &change:changes) {
    const auto &next=change.second;s.state()[change.first].dynamic=next->boundsOverride||next->styleOverride?next:std::shared_ptr<const DynamicNode>();s.dynamicChanged(change.first);
  }
  finishDynamicMutation(*this,s,index);
  endUpdate();if(!nested)s.endProcessing();return true;
}
