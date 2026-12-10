#pragma once
#include <UI/View.h>
#include <Display/Backend.h>
#include "ShadowFixtures.h"

namespace framebench {
using namespace nice_gfx;
using namespace nice_gfx::htmlui;
constexpr int samples = 9;
constexpr uint16_t background = 0x34b7;
const JpegMediaResource shadow{shadowPjpg, sizeof(shadowPjpg)};
struct Asset {
  const char *name;
  MediaDesc media;
  const uint8_t *png;
  size_t pngSize;
};
const Asset sources[] = {
  {"icon", {reinterpret_cast<const uint8_t *>(&resource), fixtureWidth, fixtureHeight, 1, 1, MediaPjpg}, pngFixture, sizeof(pngFixture)},
  {"shadow", {reinterpret_cast<const uint8_t *>(&shadow), 256, 192, 1, 1, MediaPjpg}, shadowPng, sizeof(shadowPng)}
};

struct Timings {
  int64_t us[samples]{};
  void print(const char *name, const char *phase) {
    std::sort(us, us + samples);
    Serial.printf("DIST asset=%s phase=%s n=%d min_us=%lld p50_us=%lld max_us=%lld\n", name, phase, samples,
                  (long long)us[0], (long long)us[samples/2], (long long)us[samples-1]);
  }
};

struct Rows { const Asset *source; uint16_t *color; uint8_t *alpha; size_t count; };
DrawResult row(PNGDRAW *line) {
  auto &out = *static_cast<Rows *>(line->pUser);
  if (line->iPixelType != PNG_PIXEL_TRUECOLOR_ALPHA || line->iBpp != 8 || line->iWidth != out.source->media.width ||
      line->y != int(out.count) || out.count >= out.source->media.height) return static_cast<DrawResult>(0);
  const uint8_t *pixel = line->pPixels;
  const size_t start = out.count * line->iWidth;
  for (int x = 0; x < line->iWidth; ++x, pixel += 4) {
    out.color[start+x] = uint16_t((pixel[0] >> 3) << 11 | (pixel[1] >> 2) << 5 | (pixel[2] >> 3));
    out.alpha[start+x] = pixel[3];
  }
  ++out.count;
  return static_cast<DrawResult>(1);
}
bool rows(const Asset &a, uint16_t *color, uint8_t *alpha) {
  if (png.openFLASH(const_cast<uint8_t *>(a.png), a.pngSize, row) != PNG_SUCCESS) return false;
  Rows target{&a,color,alpha,0};
  int result=png.decode(&target,0);
  png.close();
  return result==PNG_SUCCESS && target.count==a.media.height;
}
// The View consumes RGB565+A8 for both tests. The software adapter inflates
// PNG once, writes colors straight to the cache, then copies its A8 scratch.
struct SoftwarePng {
  const Asset &asset;
  uint8_t *alpha = nullptr;
  explicit SoftwarePng(const Asset &a):asset(a) {}
  ~SoftwarePng(){heap_caps_free(alpha);}
  static Status color(void *ctx,const uint8_t *,size_t,JpegDecodeTarget &target) {
    auto &s=*static_cast<SoftwarePng *>(ctx);
    const size_t count=size_t(target.width)*target.height;
    if (!s.alpha) s.alpha=static_cast<uint8_t *>(heap_caps_malloc(count,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
    if (!s.alpha || target.capacityBytes<count*2) return Status::NoMemory;
    target.strideBytes=target.width*2;
    return rows(s.asset,target.pixels,s.alpha)?Status::Ok:Status::IoError;
  }
  static Status mask(void *ctx,const uint8_t *,size_t,uint8_t *out,size_t capacity,uint16_t width,uint16_t height,size_t &stride) {
    auto &s=*static_cast<SoftwarePng *>(ctx);const size_t count=size_t(width)*height;
    if(!s.alpha||capacity<count)return Status::NoMemory;
    memcpy(out,s.alpha,count);stride=width;return Status::Ok;
  }
};

class Surface : public Backend {
public:
  Surface(uint16_t w,uint16_t h):w_(w),h_(h){}
  ~Surface(){end();}
  Status begin()override{
    if(!data)data=static_cast<uint16_t *>(heap_caps_aligned_alloc(64,size_t(w_)*h_*2,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
    return data?Status::Ok:Status::NoMemory;
  }
  void end()override{heap_caps_free(data);data=nullptr;}
  bool ready()const override{return data!=nullptr;}
  uint16_t width()const override{return w_;}
  uint16_t height()const override{return h_;}
  uint8_t rotation()const override{return 0;}
  Status setRotation(uint8_t)override{return Status::Ok;}
  Status status()const override{return Status::Ok;}
  bool supportsFrameBlit()const override{return true;}
  Status mapNativeFramebuffer(NativeFramebuffer &out)override{
    ++maps;out={data,w_,h_,w_,size_t(w_)*h_*2};return Status::Ok;
  }
  Status flush(int32_t x,int32_t y,PixelView source,bool=false)override{
    if(!source.valid()||x<0||y<0||size_t(x)+source.width>w_||size_t(y)+source.height>h_)return Status::InvalidArgument;
    for(size_t j=0;j<source.height;++j){
      auto *dest=data+(y+j)*w_+x;
      const auto *from=source.data+j*source.stride*2;
      if(source.order==PixelOrder::Native){
        if(from!=reinterpret_cast<const uint8_t *>(dest))memmove(dest,from,source.width*2);
      }else for(size_t i=0;i<source.width;++i)dest[i]=uint16_t(from[2*i]<<8|from[2*i+1]);
    }
    return Status::Ok;
  }
  Status window(int32_t,int32_t,int32_t,int32_t)override{return Status::Unsupported;}
  Status fill(uint16_t,uint32_t)override{return Status::Unsupported;}
  Status pixels(PixelView,bool=false)override{return Status::Unsupported;}
  Status finish()override{return Status::Ok;}
  uint16_t *data=nullptr;unsigned maps=0;
private:
  uint16_t w_,h_;
};
class Display : public NICE_GFX {public:explicit Display(Backend &backend):NICE_GFX(backend){}};
uint16_t blend(uint16_t fg,uint16_t bg,uint8_t a) {
  auto channel=[&](int shift,int mask){return ((((fg>>shift)&mask)*a+((bg>>shift)&mask)*(255-a)+127)/255)<<shift;};
  return uint16_t(channel(11,31)|channel(5,63)|channel(0,31));
}
uint32_t hash(uint32_t previous,uint16_t rgb){return (previous^rgb)*16777619u;}
uint32_t imageHash(const uint16_t *pixels,size_t count){
  uint32_t result=2166136261u;
  for(size_t i=0;i<count;++i)result=hash(result,pixels[i]);
  return result;
}
uint32_t expectedHash(const Asset &a,const JpegDecodeTarget &target){
  uint32_t result=2166136261u;
  for(size_t y=0;y<a.media.height;++y)
    for(size_t x=0;x<a.media.width;++x)
      result=hash(result,blend(target.pixels[y*target.strideBytes/2+x],background,target.alpha[y*target.alphaStrideBytes+x]));
  return result;
}
bool pump(View &view,uint32_t now) {
  for(int i=0;i<1024;i++){
    auto status=view.tick(now);
    if(status!=Status::Ok&&status!=Status::Busy)return false;
    if(!view.refreshing()&&!view.dirty())return true;
  }
  return false;
}
bool paint(const Asset &a,bool software,uint32_t expected,int64_t &first,int64_t &repaint) {
  Surface surface(a.media.width,a.media.height);Display display(surface);
  SoftwarePng adapter(a);
  if(display.beginChecked()!=Status::Ok)return false;
  View view(display,size_t(a.media.width)*16);
  if(software&&!view.configureJpegDecoder(SoftwarePng::color,&adapter,SoftwarePng::mask))return false;
  NodeDesc node{};node.id=1;node.kind=Kind::Media;node.parent=NoParent;node.flags=Transparent;
  node.rect={0,0,int16_t(a.media.width),int16_t(a.media.height)};node.media=&a.media;
  PageDesc page{"/",&node,1,a.media.width,a.media.height,background};
  ProjectDesc project{&page,1,0,ResourceVersion};
  if(view.mount(project)!=Status::Ok)return false;
  for(int pass=0;pass<2;++pass){
    memset(surface.data,0x55,size_t(a.media.width)*a.media.height*2);
    if(pass)view.invalidate();
    const auto before=view.jpegMediaStats();
    const int64_t start=esp_timer_get_time();
    if(!pump(view,100+pass))return false;
    (pass?repaint:first)=esp_timer_get_time()-start;
    const auto after=view.jpegMediaStats();
    const auto actual=imageHash(surface.data,size_t(a.media.width)*a.media.height);
    if(actual!=expected || after.decodedFrames-before.decodedFrames!=unsigned(!pass) ||
       (!pass && !software && after.hardwareDecodeCalls-before.hardwareDecodeCalls!=2+after.directFlashFallbacks-before.directFlashFallbacks) ||
       ((pass||software) && after.hardwareDecodeCalls!=before.hardwareDecodeCalls)){
      Serial.printf("FAIL frame asset=%s sw=%d pass=%d expected=%08lx actual=%08lx decodes=%llu hw=%llu maps=%u\n",
        a.name,software,pass,(unsigned long)expected,(unsigned long)actual,(unsigned long long)(after.decodedFrames-before.decodedFrames),
        (unsigned long long)(after.hardwareDecodeCalls-before.hardwareDecodeCalls),surface.maps);return false;
    }
  }
  return true;
}
bool assetSuite(const Asset &a,const Asset &other){
  Timings first,miss,hits,swCold,hwCold,swFrame,hwFrame;
  uint32_t pngHash=0,pjpgHash=0;
  uint64_t decodeUs=0,copyUs=0,direct=0,copied=0,retries=0;
  for(int round=0;round<samples;++round){
    {
      nice_gfx::htmlui::detail::JpegMediaCache cached;JpegDecodeTarget output;
      const int64_t start=esp_timer_get_time();
      if(cached.resolve(a.media,0,output)!=Status::Ok)return false;
      first.us[round]=esp_timer_get_time()-start;
      const auto before=cached.stats();
      decodeUs+=before.decodeMicros;copyUs+=before.copyMicros;direct+=before.directFlashCalls;
      copied+=before.copiedInputCalls;retries+=before.directFlashFallbacks;
      if(before.decodedFrames!=1||before.hardwareDecodeCalls!=2+before.directFlashFallbacks)return false;
      if(!round)pjpgHash=expectedHash(a,output);
      const int64_t cachedAt=esp_timer_get_time();
      for(int i=0;i<256;++i)if(cached.resolve(a.media,0,output)!=Status::Ok)return false;
      hits.us[round]=esp_timer_get_time()-cachedAt;
      const auto after=cached.stats();
      if(after.cacheHits-before.cacheHits!=256||after.hardwareDecodeCalls!=before.hardwareDecodeCalls)return false;
    }
    {
      nice_gfx::htmlui::detail::JpegMediaCache cached;JpegDecodeTarget output;
      if(cached.resolve(other.media,0,output)!=Status::Ok)return false;
      const auto before=cached.stats();const int64_t start=esp_timer_get_time();
      if(cached.resolve(a.media,0,output)!=Status::Ok)return false;
      miss.us[round]=esp_timer_get_time()-start;
      const auto after=cached.stats();
      if(after.decodedFrames-before.decodedFrames!=1||after.cacheHits!=before.cacheHits ||
         after.hardwareDecodeCalls-before.hardwareDecodeCalls!=2+after.directFlashFallbacks-before.directFlashFallbacks)return false;
    }
    if(!round){
      SoftwarePng adapter(a);nice_gfx::htmlui::detail::JpegMediaCache cached;cached.configure(SoftwarePng::color,&adapter,SoftwarePng::mask);
      JpegDecodeTarget output;if(cached.resolve(a.media,0,output)!=Status::Ok)return false;
      pngHash=expectedHash(a,output);
    }
    for(int pass=0;pass<2;++pass){
      const bool sw=(pass+round)%2==0;
      if(!paint(a,sw,sw?pngHash:pjpgHash,sw?swCold.us[round]:hwCold.us[round],sw?swFrame.us[round]:hwFrame.us[round]))return false;
    }
    delay(1);
  }
  first.print(a.name,"pjpg_cold");miss.print(a.name,"pjpg_engine_reused_miss");
  hits.print(a.name,"pjpg_256_hits");swCold.print(a.name,"view_png_first");hwCold.print(a.name,"view_pjpg_first");
  swFrame.print(a.name,"view_png_cached_redraw");hwFrame.print(a.name,"view_pjpg_cached_redraw");
  Serial.printf("COLD_TOTAL asset=%s n=%d decode_us=%llu copy_us=%llu direct_calls=%llu copied_calls=%llu retries=%llu\n",a.name,samples,
    (unsigned long long)decodeUs,(unsigned long long)copyUs,(unsigned long long)direct,(unsigned long long)copied,(unsigned long long)retries);
  Serial.printf("HASH asset=%s png=%08lx pjpg=%08lx checks=%d\n",a.name,(unsigned long)pngHash,(unsigned long)pjpgHash,samples*4);
  return true;
}
void run(){
  Serial.printf("SUITE v=2 backend=memory_native565 lcd=none chip=%s rev=%u cpu_mhz=%u psram_bytes=%u free_psram=%u\n",
    ESP.getChipModel(),unsigned(ESP.getChipRevision()),unsigned(ESP.getCpuFreqMHz()),unsigned(ESP.getPsramSize()),unsigned(ESP.getFreePsram()));
  for(unsigned i=0;i<2;++i)if(!assetSuite(sources[i],sources[1-i])){Serial.printf("FAIL suite asset=%s\n",sources[i].name);return;}
  Serial.println("PASS PJPG_SUITE");
}
} // namespace framebench
