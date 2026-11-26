// Included inside View::Impl. On a portrait backend with physical deck
// composition, retain independently painted rounded cards and a rotated base.
using HomeDeckMemory=std::unique_ptr<uint16_t,void(*)(void*)>;
struct HomeDeckSprite {
  HomeDeckMemory storage{nullptr,platform::freeUiMemory};
  Image image;
  uint64_t titleRevision=0;
  size_t capacity=0;
  uint16_t width=0,height=0,pitch=0,alphaCorner=0;
  DirtyRect content;
};
HomeDeckSprite homeDeckSprites[4];
HomeDeckMemory homeDeckScratch{nullptr,platform::freeUiMemory},homeDeckBackdrop{nullptr,platform::freeUiMemory};
size_t homeDeckScratchPixels=0,homeDeckBackdropPixels=0;
uint64_t homeDeckBackdropRevision=UINT64_MAX;
bool homeDeckMotionComposed=false;

void clearHomeDeckOwners(){
  homeDeckMotionComposed=false;
  for(auto &sprite:homeDeckSprites){sprite.image={};sprite.width=0;}
}

bool ensureHomeDeckMemory(HomeDeckMemory &memory,size_t &capacity,size_t bytes){
  if(memory&&capacity>=bytes)return true;
  auto *pixels=static_cast<uint16_t*>(platform::allocateRetained(bytes+63));
  if(!pixels){++stats.homeDeckAllocationFailures;return false;}
  memory.reset(pixels);capacity=bytes;return true;
}

static uint16_t *alignedHomeDeckPixels(const HomeDeckMemory &memory){
  return reinterpret_cast<uint16_t*>((reinterpret_cast<uintptr_t>(memory.get())+63u)&~uintptr_t(63u));
}

static int homeDeckPitch(int height){return (height+31)&~31;}

static void transposeHomeDeckPixels(uint16_t *output,int pitch,const uint16_t *input,int width,int height){
  constexpr int tileWidth=32,tileHeight=16;
  uint16_t block[tileWidth*tileHeight];
  for(int x=0;x<width;x+=tileWidth)for(int top=0;top<height;top+=tileHeight){
    const int columns=std::min(tileWidth,width-x),rows=std::min(tileHeight,height-top);
    for(int row=0;row<rows;++row)std::memcpy(block+row*tileWidth,
      input+size_t(top+row)*width+x,size_t(columns)*sizeof(uint16_t));
    for(int column=0;column<columns;++column){
      auto *target=output+size_t(x+column)*pitch+height-top-rows;
      for(int row=0;row<rows;++row)target[row]=block[(rows-1-row)*tileWidth+column];
    }
  }
}

void rotateHomeDeckPixels(uint16_t *output,const uint16_t *input,int width,int height){
  ProfileTimer timer(*this,&RuntimeStats::homeDeckRotateMicros);
  transposeHomeDeckPixels(output,height,input,width,height);
}

void rotateHomeDeckPixels(Backend &panel,uint16_t *output,int pitch,const uint16_t *input,int width,int height){
  ProfileTimer timer(*this,&RuntimeStats::homeDeckRotateMicros);
  if(!panel.rotateRgb565Clockwise({input,size_t(width),size_t(height)},
     {output,size_t(height),size_t(width),size_t(pitch),size_t(pitch)*width*sizeof(uint16_t)}))
    transposeHomeDeckPixels(output,pitch,input,width,height);
}

static uint16_t unpremultiplyHomeDeckColor(uint16_t color,int alpha){
  if(!alpha||alpha==255)return color;
  const auto channel=[alpha](int value,int max){return std::min(max,(value*255+alpha/2)/alpha);};
  return uint16_t(channel(color>>11,31)<<11|channel((color>>5)&63,63)<<5|channel(color&31,31));
}

bool paintHomeDeckSprite(Backend &panel,HomeDeckSprite &sprite,uint16_t root,uint16_t title,uint16_t media,FrameCache &geometry){
  ProfileTimer timer(*this,&RuntimeStats::homeDeckSpriteMicros);
  const auto &p=*rasterFrame.current.page;
  const auto &values=rasterFrame.current.values;
  const Rect box=geometry.nodes[root].rect;
  const Rect photo=media==NoParent?Rect{}:geometry.nodes[media].rect;
  if(box.width<=0||box.height<=0||box.width>384||box.height>600)return false;
  const auto &style=styleFor(p,values,root);
  const int border=std::min<int>(style.radius+2,std::min(box.width,box.height)/2);
  if(!style.radius||border>32||(media!=NoParent&&style.gradient))return false;
  const size_t count=size_t(box.width)*box.height;
  const int pitch=homeDeckPitch(box.height);
  const size_t rotatedCount=size_t(pitch)*box.width;
  if(!ensureHomeDeckMemory(sprite.storage,sprite.capacity,2*rotatedCount+count)||
     !ensureHomeDeckMemory(homeDeckScratch,homeDeckScratchPixels,(2*count+63u)&~size_t(63u)))return false;
  sprite.width=0;
  auto *savedCache=paintCache;const auto previousOrder=renderOrder;
  const int32_t savedX=paintOffsetX,savedY=paintOffsetY;
  paintCache=&geometry;paintOffsetX=-box.x;paintOffsetY=-box.y;renderOrder=PixelOrder::Native;
  struct Restore {
    Impl &view;FrameCache *cache;PixelOrder order;int32_t x,y;
    ~Restore(){view.canvas.detach();view.paintCache=cache;
      view.renderOrder=order;view.paintOffsetX=x;view.paintOffsetY=y;}
  } restore{*this,savedCache,previousOrder,savedX,savedY};
  const DirtyRect tile(0,0,box.width,box.height);
  auto *const scratch=alignedHomeDeckPixels(homeDeckScratch);
  if(canvas.attach(tile,scratch,count,box.width,PixelOrder::Native)!=Status::Ok)return false;
  canvas.setNativeFillHandler(nullptr,nullptr);
  canvas.fillRect(0,0,box.width,box.height,0);
  const std::array<uint16_t,3> nodes{root,std::min(title,media),std::max(title,media)};
  for(const uint16_t node:nodes){
    if(node==NoParent)continue;
    auto &g=geometry.nodes[node];
    if(node==title&&!g.lineCount)prepareText(p,geometry,g,p.nodes[node],values[node],styleFor(p,values,node));
    const Rect rect=intersect({g.rect.x-box.x,g.rect.y-box.y,g.rect.width,g.rect.height},{0,0,box.width,box.height});
    if(rect.width<=0||rect.height<=0)continue;
    canvas.setViewport(rect.x,rect.y,rect.width,rect.height,false);paintNode(node,rect);
  }
  auto *pixels=alignedHomeDeckPixels(sprite.storage);
  auto *alpha=reinterpret_cast<uint8_t*>(pixels+rotatedCount);
  rotateHomeDeckPixels(panel,pixels,pitch,scratch,box.width,box.height);
  std::memset(alpha,255,count);
  // The middle of an opaque card is exact. Derive only its rounded edge
  // coverage by painting over white, independent of the original wallpaper.
  uint16_t *const corner=scratch;
  for(const int32_t top:std::array<int32_t,2>{0,box.height-border})
    for(const int32_t left:std::array<int32_t,2>{0,box.width-border}){
    if(canvas.attach({left,top,border,border},corner,size_t(border)*border,border,PixelOrder::Native)!=Status::Ok)return false;
    canvas.fillRect(left,top,border,border,0xffff);
    paintNode(root,{left,top,border,border});
    for(int y=0;y<border;++y)for(int x=0;x<border;++x){
      const int column=box.height-1-top-y;
      const size_t at=size_t(left+x)*pitch+column;
      const int uncovered=std::max(0,int((corner[y*border+x]>>5)&63)-int((pixels[at]>>5)&63));
      const int coverage=255-(uncovered*255+31)/63;
      alpha[size_t(left+x)*box.height+column]=uint8_t(coverage);
      pixels[at]=unpremultiplyHomeDeckColor(pixels[at],coverage);
    }
  }
  sprite.image=media==NoParent?Image{}:values[media].image;sprite.titleRevision=values[title].text.revision;
  sprite.width=uint16_t(box.width);sprite.height=uint16_t(box.height);
  sprite.pitch=uint16_t(pitch);sprite.alphaCorner=uint16_t(border);
  sprite.content={photo.x-box.x,photo.y-box.y,photo.width,photo.height};
  ++stats.homeDeckSpriteBuilds;
  return true;
}

Status composeHomeDeck(Backend &panel,bool &geometryPrepared){
  if(!homeUnderlay.frame||homeUnderlay.roots[2]==NoParent||!panel.supportsCachedDeckComposition())return Status::Unsupported;
  const auto &area=homeUnderlay.area;
  const auto &p=*rasterFrame.current.page;
  const auto &values=rasterFrame.current.values;
  auto &geometry=rasterFrame.current.geometry;
#if NICE_GFX_UI_HOME_OVERLAY_VERSION >= 3
  const uint16_t footer=homeUnderlay.footer;
#else
  constexpr uint16_t footer=NoParent;
#endif
  const uint16_t roots[]={homeUnderlay.roots[0],homeUnderlay.roots[1],homeUnderlay.roots[2],footer};
  const int rootCount=footer==NoParent?3:4;
  const bool revealing=footer!=NoParent&&behaviorVisualMoving();
  const bool precedingMotion=homeDeckMotionComposed;
  homeDeckMotionComposed=false;
  bool moving=revealing,eligible=true,rebuilt=false;
  bool staticEligible=snapshotPressed<0&&snapshotFocus<0;
  CachedDeckLayer layers[4];size_t count=0;
#if NICE_GFX_UI_SUBTREE_DAMAGE_RANGES
  const bool ranged=&p==&page()&&prepareSubtreeRanges();
#endif
  for(uint16_t i=0;i<p.count;++i){
    const auto &value=values[i];
    if(value.flags&Hidden){
      // Visibility also checks each ancestor, so the whole proven branch is hidden.
#if NICE_GFX_UI_SUBTREE_DAMAGE_RANGES
      if(ranged&&subtreeEnds[i]!=NoParent)i=uint16_t(subtreeEnds[i]-1);
#endif
      continue;
    }
    if(homeUnderlay.prefixNodes[i])continue;
    int slot=-1;
    for(int j=0;j<rootCount;++j)if(i==roots[j]||value.parent==roots[j])slot=j;
    if(slot>=0){
      if(i==roots[slot]||i==homeUnderlay.titles[slot]||
         (slot<3&&i==homeUnderlay.images[slot]))continue;
      if(visible(p,values,i))return Status::Unsupported;
      continue;
    }
    // Only invisible hit regions and ordinary transparent grouping layers
    // may sit between the warmed background and the independent cards.
    if((value.kind==Kind::Container||value.kind==Kind::Button)&&
       (value.flags&(i==snapshotPressed?ActiveTransparent:Transparent))&&!styleFor(p,values,i).borderWidth&&
       !*value.text.c_str()&&!p.nodes[i].motion)continue;
    if(!visible(p,values,i)||!opacity(p,values,i))continue;
    const auto overlap=intersect(behaviorClip(i,intersect(rect(p,values,i),clip(p,values,i))),area);
    if(overlap.width>0&&overlap.height>0)return Status::Unsupported;
  }
  for(int slot=0;slot<rootCount;++slot){
    const uint16_t root=roots[slot];
    const auto &value=values[root];
    if(!visible(p,values,root))continue;
    const Rect r=rect(p,values,root);
    const Rect clipping=intersect(behaviorClip(root,clip(p,values,root)),area);
    const auto intersection=intersect(r,clipping);
    const bool visibleNow=intersection.width>0&&intersection.height>0;
    const bool boundsMoving=value.dynamic&&value.dynamic->boundsOverride;
    moving=moving||boundsMoving;
    // Recycled slots acquire their next app while they are still clipped.
    // Build its sprite then, so the release animation can reuse it.
    if(opacity(p,values,root)!=255||value.kind!=Kind::Container||(value.flags&(Transparent|Disabled))||p.nodes[root].motion)return Status::Unsupported;
    const uint16_t title=homeUnderlay.titles[slot],media=slot<3?homeUnderlay.images[slot]:NoParent;
    if(title==NoParent||values[title].parent!=root||values[title].kind!=p.nodes[title].kind||
       !visible(p,values,title,true)||opacity(p,values,title)!=255)return Status::Unsupported;
    if(root!=footer&&(media==NoParent||!values[media].imageOverride||!values[media].image.valid()||
       values[media].parent!=root||values[media].kind!=Kind::Media||
       !visible(p,values,media,true)||opacity(p,values,media)!=255))return Status::Unsupported;
    const auto &titlePose=values[title].dynamic;
    moving=moving||(titlePose&&titlePose->boundsOverride);
    staticEligible=staticEligible&&!(value.dynamic&&value.dynamic->styleOverride)&&
      !(titlePose&&titlePose->styleOverride)&&!(values[title].flags&Disabled);
    if(media!=NoParent){const auto &imagePose=values[media].dynamic;moving=moving||(imagePose&&imagePose->boundsOverride);}
    auto &sprite=homeDeckSprites[slot];
    if(!sprite.width||(media!=NoParent&&sprite.image.impl_!=values[media].image.impl_)||
       sprite.titleRevision!=values[title].text.revision){
      if(!geometryPrepared){prepareFrameGeometry(p,values,geometry);geometryPrepared=true;}
      if(paintHomeDeckSprite(panel,sprite,root,title,media,geometry))rebuilt=true;
      else eligible=false;
    }
    if(!eligible||!visibleNow)continue;
    const auto *pixels=alignedHomeDeckPixels(sprite.storage);
    auto &layer=layers[count++];
    layer.pixels={pixels,sprite.height,sprite.width,sprite.pitch};
    layer.alpha=reinterpret_cast<const uint8_t*>(pixels+size_t(sprite.width)*sprite.pitch);
    layer.alphaCorner=sprite.alphaCorner;
    layer.area={r.x,r.y,r.width,r.height};layer.clip={clipping.x,clipping.y,clipping.width,clipping.height};
    if(media!=NoParent){
      const auto photo=rect(p,values,media);
      layer.sourceContent=sprite.content;
      layer.targetContent={photo.x-r.x,photo.y-r.y,photo.width,photo.height};
    }
  }
  // Keep ordinary static cards on the cached path after their last pose.
  // Focus and custom styles still fall back to the full painter at rest.
  if(!eligible||(!moving&&!rebuilt&&!precedingMotion&&!staticEligible)||(!count&&!revealing))return Status::Unsupported;
  const int backdropPitch=homeDeckPitch(area.height);
  if(homeDeckBackdropRevision!=homeUnderlay.revision){
    if(!ensureHomeDeckMemory(homeDeckBackdrop,homeDeckBackdropPixels,size_t(area.width)*backdropPitch*2))return Status::Unsupported;
    rotateHomeDeckPixels(panel,alignedHomeDeckPixels(homeDeckBackdrop),backdropPitch,homeUnderlay.pixels.get(),area.width,area.height);
    homeDeckBackdropRevision=homeUnderlay.revision;
  }
  ++stats.homeDeckAttempts;
  ProfileTimer timer(*this,&RuntimeStats::homeDeckComposeMicros);
  const auto status=panel.composeCachedDeckFrame({{alignedHomeDeckPixels(homeDeckBackdrop),size_t(area.height),size_t(area.width),size_t(backdropPitch)},
      {area.x,area.y,area.width,area.height},layers,count});
  if(status==Status::Ok){++stats.homeDeckComposed;homeDeckMotionComposed=moving;}
  return status;
}
