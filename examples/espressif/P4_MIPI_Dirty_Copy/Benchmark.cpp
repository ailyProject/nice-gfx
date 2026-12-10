#include <NICE_GFX.h>
#include <Arduino.h>
#if !NICE_GFX_TARGET_ESP32P4X
#error "Select ESP32P4X (postv3) with PSRAM for the ESP32-P4X-C5-Function-EV-Board."
#endif
#include <Display/Presets/All.h>
#include <Display/DisplayAccess.h>
#include <esp_cache.h>
#include <esp_timer.h>
#include <algorithm>
#include <memory>
using namespace nice_gfx;
namespace {
using Board = Esp32P4XC5FunctionEvBoardDisplay;
constexpr unsigned screenW = Board::NativeWidth, screenH = Board::NativeHeight;
constexpr int targetY=112;
constexpr uint16_t base=0x3159;
struct Case { const char *name; unsigned w,h,stride,x; bool unaligned=false,wire=false; };
const Case cases[]={
  {"bar32x128",32,128,64,64}, {"tile64x64",64,64,64,66},
  {"padded128x64",128,64,160,68}, {"tile128x128",128,128,128,72},
  {"band256x32",256,32,256,48}, {"padded384x96",384,96,416,48},
  {"card320x240",320,240,320,64}, {"block448x320",448,320,448,16},
  {"narrow64x160",64,160,64,64}, {"oddX128x64",128,64,128,67},
  {"unaligned128x64",128,64,128,76,true}, {"wire128x128",128,128,128,64,false,true},
  {"packed128x64",128,64,128,80}, {"fullwidth",screenW,16,screenW,0}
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
    if(uint32_t(esp_timer_get_time())-waitStarted>150000){Serial.println("FAIL scan phase");return false;}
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
  const auto cpuPixels = copies.cpuPixels - cpu;
  const auto accelerated = copies.ppaPixels - ppa + copies.gdmaPixels - gdma + twoPixels;
  const bool routed = copies.dma2dCopyFailures == fails && cpuPixels + accelerated == c.w*c.h &&
                      (automatic || accelerated == 0);
  Serial.printf("ROW case=%s pair=%u path=%s us=%u status=%u bad=%u routed=%u phase=%u cpu=%llu ppa=%llu gdma=%llu dma2d=%llu\n",
    c.name,pair,automatic?"auto":"cpu",us,unsigned(st),bad,unsigned(routed),phase,cpuPixels,copies.ppaPixels-ppa,copies.gdmaPixels-gdma,twoPixels);
  return !bad&&routed&&st==Status::Ok;
}
bool round(bool automatic,unsigned pair){
  copies={};
  // Both arms inspect the same single-buffer layout and use the board's panel timings.
  auto cfg = Board::configuration();
  cfg.frameAtomic = false;
  cfg.dpi.num_fbs = 1;
  if (!automatic) cfg.useDma2d = cfg.useGdma = cfg.usePpa = false;
  cfg.copyStats=&copies;cfg.scanStats=&scans;
  std::unique_ptr<Board> lcd(new (std::nothrow) Board(cfg));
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
  size_t pixels = 0;
  for (const auto &c : cases) {
    if (c.x + c.w > screenW || targetY + c.h >= screenH) { Serial.println("FAIL test geometry"); return; }
    pixels = std::max(pixels, size_t(c.stride) * c.h + size_t(c.unaligned));
  }
  source=static_cast<uint16_t*>(heap_caps_aligned_alloc(128,pixels*sizeof(uint16_t),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
  if (!source) { Serial.println("FAIL source allocation; check PSRAM"); return; }
  Serial.printf("READY MIPI dirty copy %ux%u; send r. cpu_mhz=%u rev=%u\n",screenW,screenH,(unsigned)getCpuFrequencyMhz(),(unsigned)ESP.getChipRevision());
}
void loop(){if(Serial.available()&&Serial.read()=='r')Serial.println(source&&run()?"PASS MIPI dirty copy":"FAIL MIPI dirty copy");delay(1);}
