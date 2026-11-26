// Included inside View::Impl. Horizontal motion mostly changes a card's
// screen position and height. Keep exact horizontally scaled Native565 rows
// so each new pose only chooses a source row and copies its clipped span.
struct HomeThumbnailRows {
  Image image;
  int32_t width=0;
  size_t capacity=0;
  uint32_t used=0;
  std::unique_ptr<uint16_t,void(*)(void*)> pixels{nullptr,platform::freeUiMemory};
};
HomeThumbnailRows homeThumbnailRows[3];
uint32_t homeThumbnailClock=0;

void clearHomeThumbnailOwners(){
  for(auto &rows:homeThumbnailRows)rows.image={};
}

#if defined(__GNUC__) && !defined(__clang__)
__attribute__((noinline,optimize("O3")))
#endif
bool paintHomeThumbnailRows(const Image &image,Rect target,Rect clipped,const MediaRoundClip &clip){
  constexpr size_t maxWidth=384,maxSourceRows=256;
  if(!homeUnderlay.frame||buildingSurface||target.width<=0||target.height<=0||
     size_t(target.width)>maxWidth)return false;
  const auto source=image.view();
  const auto area=intersect(target,clipped);
  if(!source.pixels||source.format!=ImageFormat::RGB565||source.order!=PixelOrder::Native||
     !source.height||source.height>maxSourceRows||source.width>=size_t(target.width)||
     ((reinterpret_cast<uintptr_t>(source.pixels)|source.strideBytes)&1)||
     area.width*4<target.width*3||area.height<target.height/2)return false;
  HomeThumbnailRows *slot=nullptr,*oldest=&homeThumbnailRows[0];
  for(auto &rows:homeThumbnailRows){
    if(!rows.image.valid()||rows.used<oldest->used)oldest=&rows;
    if(rows.image.impl_==image.impl_){slot=&rows;break;}
  }
  if(!slot)slot=oldest;
  if(slot->image.impl_!=image.impl_||slot->width!=target.width){
    const size_t count=size_t(target.width)*source.height;
    if(slot->capacity<count){
      // Keep generous row capacity so an animated width change rarely needs
      // to allocate. Source ownership is unchanged on allocation failure.
      const size_t capacity=std::min(maxWidth,(size_t(target.width)+31)&~size_t(31))*source.height;
      auto *pixels=static_cast<uint16_t*>(platform::allocateRetained(capacity*sizeof(uint16_t)));
      if(!pixels)return false;
      slot->pixels.reset(pixels);slot->capacity=capacity;
    }
    uint16_t column[maxWidth];
    for(int32_t x=0;x<target.width;++x)column[x]=uint16_t(size_t(x)*source.width/target.width);
    auto *out=slot->pixels.get();
    for(size_t y=0;y<source.height;++y){
      const auto *in=static_cast<const uint16_t*>(source.pixels)+y*(source.strideBytes/2);
      for(int32_t x=0;x<target.width;++x)*out++=in[column[x]];
    }
    slot->image=image;slot->width=target.width;
  }
  slot->used=++homeThumbnailClock;
  for(int32_t y=area.y;y<area.y+area.height;++y){
    int32_t left=area.x,right=area.x+area.width;clip.span(y,left,right);
    if(left>=right)continue;
    const size_t sourceY=size_t(y-target.y)*source.height/target.height;
    const auto *pixels=slot->pixels.get()+sourceY*target.width+left-target.x;
    canvas.blit(left,y,PixelView(pixels,right-left,1,0,PixelOrder::Native));
  }
  ++stats.rgb565NativeCopies;
  return true;
}
