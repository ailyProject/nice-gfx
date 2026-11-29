#include <NICE_GFX.h>
#include <Arduino.h>
#if defined(CONFIG_IDF_TARGET_ESP32P4) && NICE_GFX_P4_SYSTEM_MODAL_ACCELERATION_DEFAULT
#include <Display/Presets/All.h>
#include <Display/DisplayAccess.h>
#include <esp_cache.h>
#include <esp_timer.h>
#include <algorithm>
#include <memory>
using namespace nice_gfx;
namespace {
constexpr size_t screenW=480,screenH=800;
constexpr int targetY=112;
constexpr uint16_t base=0x3159;
struct Case { const char *name;unsigned w,h,stride,x;bool expect2d; bool unaligned=false,wire=false; };
const Case cases[]={
  {"bar32x128",32,128,64,64,false}, {"tile64x64",64,64,64,66,false},
  {"padded128x64",128,64,160,68,false}, {"tile128x128",128,128,128,72,true},
  {"band256x32",256,32,256,48,true}, {"padded384x96",384,96,416,48,false},
  {"card320x240",320,240,320,64,true}, {"block448x320",448,320,448,16,true},
  {"narrow64x160",64,160,64,64,false}, {"oddX128x64",128,64,128,67,false},
  {"unaligned128x64",128,64,128,76,false,true}, {"wire128x128",128,128,128,64,false,false,true},
  {"packed128x64",128,64,128,80,true}, {"fullwidth480x16",480,16,480,0,false}
};
VideoCopyStats copies;
VideoScanStats scans;
uint16_t *source=nullptr;
uint16_t guard(unsigned y,unsigned seed){return uint16_t(base ^ 0x8f67 ^ y ^ seed);}
uint16_t pattern(unsigned x,unsigned y,unsigned seed){return uint16_t((x*1453u ^ y*4537u ^ seed*8191u)+((x*y)>>3));}
bool trial(NICE_GFX &display,Backend &panel,NativeFramebuffer &fb,const Case &c,bool automatic,unsigned pair){
  const unsigned seed=(pair+1)*7;
  const bool wire=c.wire,unaligned=c.unaligned;
  auto input=source+int(unaligned);
  const bool left=c.x>0,right=c.x+c.w<screenW;
  for(unsigned y=0;y<c.h;++y){
    uint16_t *row=fb.pixels+(targetY+y)*fb.stride;
    for(unsigned x=0;x<c.stride;++x){
      uint16_t rgb=pattern(x,y,seed);
      input[y*c.stride+x]=wire?__builtin_bswap16(rgb):rgb;
    }
    std::fill(row+c.x,row+c.x+c.w,uint16_t(~pattern(1,1,seed)));
    if(left)row[c.x-1]=guard(y,seed);
    if(right)row[c.x+c.w]=guard(y,seed);
  }
  const DirtyRect roi(c.x,targetY,c.w,c.h);
  const PixelView src(input,c.w,c.h,c.stride,wire?PixelOrder::Wire:PixelOrder::Native);
  const uint64_t cpu=copies.cpuPixels,ppa=copies.ppaPixels,gdma=copies.gdmaPixels,two=copies.dma2dCopyPixels;
  const uint32_t fails=copies.dma2dCopyFailures;
  // The preceding upload has different duration on each arm. Start the next
  // timed upload at the same LCD scan phase so that bandwidth contention is
  // comparable. Sampling the phase and waiting for it happen outside timing.
  uint32_t start=0,phase=0;
  const uint32_t waitStarted=uint32_t(esp_timer_get_time());
  do {
    const uint32_t from=scans.frames();
    while(scans.frames()==from){
      if(uint32_t(esp_timer_get_time())-waitStarted>150000){Serial.println("FAIL no scan");return false;}
      delayMicroseconds(10);
    }
    uint32_t edge;
    if(!scans.timestamp(scans.frames(),edge)){Serial.println("FAIL no timestamp");return false;}
    do {start=uint32_t(esp_timer_get_time());phase=start-edge;} while(phase<1600);
  } while(phase>1630);
  auto st=panel.beginFrame(&roi,1);
  if(st==Status::Ok)st=display.flush(c.x,targetY,src,false);
  if(st==Status::Ok)st=panel.commitFrame();
  const uint32_t us=uint32_t(esp_timer_get_time())-start;
  unsigned bad=0;
  for(unsigned y=0;y<c.h;++y){
    const uint16_t *row=fb.pixels+(targetY+y)*fb.stride;
    for(unsigned x=0;x<screenW;++x){
      const uint16_t want=x>=c.x&&x<c.x+c.w?pattern(x-c.x,y,seed):
        ((left&&x==c.x-1)||(right&&x==c.x+c.w))?guard(y,seed):base;
      bad+=row[x]!=want;
    }
  }
  for(unsigned x=0;x<screenW;++x)
    bad+=fb.pixels[(targetY-1)*fb.stride+x]!=base||fb.pixels[(targetY+c.h)*fb.stride+x]!=base;
  const auto twoPixels=copies.dma2dCopyPixels-two;
  const bool routed=twoPixels==(automatic&&c.expect2d?c.w*c.h:0u)&&copies.dma2dCopyFailures==fails&&
    copies.ppaPixels-ppa+copies.cpuPixels-cpu+copies.gdmaPixels-gdma+twoPixels==c.w*c.h;
  Serial.printf("ROW case=%s pair=%u path=%s us=%u status=%u bad=%u routed=%u phase=%u cpu=%llu ppa=%llu gdma=%llu dma2d=%llu\n",
    c.name,pair,automatic?"auto":"legacy",us,unsigned(st),bad,unsigned(routed),phase,copies.cpuPixels-cpu,copies.ppaPixels-ppa,copies.gdmaPixels-gdma,twoPixels);
  return !bad&&routed&&st==Status::Ok;
}
bool round(bool automatic,unsigned pair){
  copies={};
  // Use exactly the preset default on the auto arm, explicit user override on legacy.
  auto cfg=Jc4880P443CIWDisplay::configuration();
  if(!automatic)cfg.useDma2d=false;
  cfg.copyStats=&copies;cfg.scanStats=&scans;
  std::unique_ptr<Jc4880P443CIWDisplay> lcd(new (std::nothrow) Jc4880P443CIWDisplay(cfg));
  if(!lcd||lcd->beginChecked()!=Status::Ok){Serial.println("FAIL display init");return false;}
  Backend *panel=detail::DisplayAccess::panel(*lcd);
  NativeFramebuffer fb;
  if(!panel||panel->mapNativeFramebuffer(fb)!=Status::Ok||fb.width!=screenW||fb.height!=screenH||fb.stride!=screenW){Serial.println("FAIL map");return false;}
  if(lcd->flush(0,0,PixelView(nullptr,128,64),false)!=Status::InvalidArgument||
     lcd->flush(0,0,PixelView(source,128,64,127),false)!=Status::InvalidArgument){Serial.println("FAIL bad inputs");return false;}
  for(const auto &c:cases){
    std::fill_n(fb.pixels,fb.height*fb.stride,base);
    if(esp_cache_msync(fb.pixels,fb.bytes,ESP_CACHE_MSYNC_FLAG_DIR_C2M)!=ESP_OK)return false;
    if(!trial(*lcd,*panel,fb,c,automatic,pair))return false;
  }
  // Let DMA scan an interval before shutting down this instance.
  delay(38);
  panel->end();
  return true;
}
bool run(){
  for(unsigned i=0;i<10;++i)for(unsigned arm=0;arm<2;++arm)if(!round(((i+arm)&1)!=0,i))return false;
  return true;
}
}
void setup(){
  Serial.begin(115200);
  source=static_cast<uint16_t*>(heap_caps_aligned_alloc(128,448*320*2+128,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
  Serial.printf("READY PUBLIC DMA2D cpu_mhz=%u rev=%u\n",(unsigned)getCpuFrequencyMhz(),(unsigned)ESP.getChipRevision());
}
void loop(){if(Serial.available()&&Serial.read()=='r')Serial.println(source&&run()?"PASS DMA2D":"FAIL DMA2D");delay(1);}


#else
void setup(){
  Serial.begin(115200);
  Serial.println("P4_MIPI_Dirty_Copy requires JC4880P443C_I_W, P4 revision 1.3 and IDF 5.5.5.");
}
void loop(){delay(1000);}
#endif