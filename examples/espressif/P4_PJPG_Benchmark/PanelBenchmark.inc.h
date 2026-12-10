#pragma once
#include <Display/Presets/All.h>
#include <Display/DisplayAccess.h>
#if NICE_GFX_PJPG_REDRAW_AB
#include <UI/detail/PjpgRaster.h>
#endif

namespace panel_benchmark {
using namespace nice_gfx::htmlui;
using nice_gfx::Status;
constexpr uint16_t leftBackground = 0x1929, rightBackground = 0xfeb6;
#if NICE_GFX_PJPG_BENCH_P4_LCD
#if !defined(CONFIG_IDF_TARGET_ESP32P4) || NICE_GFX_PJPG_BENCH_KORVO_LCD
#error Select only the P4 LCD mode for the Guition JC4880P443C_I_W.
#endif
constexpr int width = 480, height = 800;
constexpr const char *board = "JC4880P443C_I_W", *controller = "ST7701", *testName = "P4_PANEL";
constexpr Rect bounds[] = {{112, 72, 256, 256}, {80, 480, 320, 240}};
constexpr Rect secondHalf = {0, height/2, width, height/2};
nice_gfx::VideoScanStats scanStats;
nice_gfx::VideoCopyStats copyStats;
nice_gfx::MipiConfig configuration() {
  auto config = nice_gfx::Jc4880P443CIWDisplay::configuration();
  config.scanStats = &scanStats;
  config.copyStats = &copyStats;
  return config;
}
nice_gfx::Jc4880P443CIWDisplay display(configuration());
nice_gfx::PixelView scanPixels() {
  // This board's preset has exactly one SDK-owned RGB565 scanout framebuffer.
  nice_gfx::NativeFramebuffer frame;
  if (nice_gfx::detail::DisplayAccess::panel(display)->mapNativeFramebuffer(frame)!=Status::Ok)
    return {nullptr,0};
  return {frame.pixels,frame.width,frame.height,frame.stride};
}
#else
#if !defined(CONFIG_IDF_TARGET_ESP32S31)
#error The Korvo LCD mode requires the ESP32-S31-Korvo-1 board.
#endif
constexpr int width = 800, height = 480;
constexpr const char *board = "Korvo1", *controller = "ST7262", *testName = "KORVO_PANEL";
// Each image spans several 16-row tiles and is scaled over a different background.
constexpr Rect bounds[] = {{72, 112, 256, 256}, {440, 120, 320, 240}};
constexpr Rect secondHalf = {width/2, 0, width/2, height};
nice_gfx::Esp32S31Korvo1Display display;
auto &scanStats=display.scanStats();
auto &copyStats=display.copyStats();
nice_gfx::PixelView scanPixels(){return nice_gfx::detail::DisplayAccess::panel(display)->presentedPixels();}
#endif
NodeDesc nodes[3]{};
PageDesc page{"/", nodes, 3, width, height, leftBackground};
ProjectDesc project{&page, 1, 0, ResourceVersion};
bool ready = false;

bool begin() {
  if (ready) return true;
  int64_t start = esp_timer_get_time();
  Status status = display.beginChecked();
  Serial.printf("LCD_BEGIN board=%s controller=%s status=%u elapsed_us=%lld w=%d h=%d\n",
                board, controller, unsigned(status), (long long)(esp_timer_get_time() - start), display.width(), display.height());
  if (status != Status::Ok || display.width() != width || display.height() != height) return false;
  nodes[0].id = 1;
  nodes[0].kind = Kind::Container;
  nodes[0].parent = NoParent;
  nodes[0].rect = secondHalf;
  nodes[0].style.background = rightBackground;
  for (int i = 0; i < 2; ++i) {
    auto &node = nodes[i + 1];
    node.id = i + 2;
    node.kind = Kind::Media;
    node.parent = NoParent;
    node.flags = Transparent;
    node.rect = bounds[i];
    node.media = &framebench::sources[i].media;
  }
  ready = true;
  return true;
}

uint16_t pixelAt(const nice_gfx::PixelView &scan, int x, int y) {
  auto *line = reinterpret_cast<const uint16_t *>(scan.data) + y * scan.stride;
  return scan.order == nice_gfx::PixelOrder::Native ? line[x] : __builtin_bswap16(line[x]);
}

// Route the two fixture sizes through the same PNGdec adapter as the RAM suite.
struct PanelPng {
  framebench::SoftwarePng icon{framebench::sources[0]}, shadow{framebench::sources[1]};
  unsigned decoded=0;
  framebench::SoftwarePng *find(uint16_t w,uint16_t h) {
    for(auto *entry : {&icon,&shadow}) {
      if(entry->asset.media.width==w && entry->asset.media.height==h)return entry;
    }
    return nullptr;
  }
  static Status color(void *ctx,const uint8_t *data,size_t n,JpegDecodeTarget &target) {
    auto &self=*static_cast<PanelPng *>(ctx);
    auto *entry=self.find(target.width,target.height);
    if(!entry)return Status::InvalidArgument;
    ++self.decoded;
    return framebench::SoftwarePng::color(entry,data,n,target);
  }
  static Status mask(void *ctx,const uint8_t *data,size_t n,uint8_t *dst,size_t capacity,uint16_t w,uint16_t h,size_t &stride) {
    auto *entry=static_cast<PanelPng *>(ctx)->find(w,h);
    return entry ? framebench::SoftwarePng::mask(entry,data,n,dst,capacity,w,h,stride) : Status::InvalidArgument;
  }
};

// Re-decode both planes outside the timer and compare with the actual presented
// LCD framebuffer. The reference uses the authored geometry and RGB565 blend.
bool verify(uint32_t &hash, unsigned &mismatches,bool software) {
  auto scan = scanPixels();
  if (!scan.valid() || scan.width != width || scan.height != height) return false;
  PanelPng pngReference;
  detail::JpegMediaCache reference;
  if(software)reference.configure(PanelPng::color,&pngReference,PanelPng::mask);
  JpegDecodeTarget images[2];
  for (int i = 0; i < 2; ++i) {
    if (reference.resolve(framebench::sources[i].media, 0, images[i], i + 1) != Status::Ok || !images[i].alpha) return false;
  }
  hash = 2166136261u;
  mismatches = 0;
  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      int i = x >= secondHalf.x && y >= secondHalf.y;
      auto &box = bounds[i];
      uint16_t expected = i ? rightBackground : leftBackground;
      if (x >= box.x && x < box.x + box.width && y >= box.y && y < box.y + box.height) {
        const auto &image = images[i];
        size_t sx = (x - box.x) * image.width / box.width, sy = (y - box.y) * image.height / box.height;
        expected = framebench::blend(image.pixels[sy * (image.strideBytes / 2) + sx], expected,
                                     image.alpha[sy * image.alphaStrideBytes + sx]);
      }
      uint16_t actual = pixelAt(scan, x, y);
      if (actual != expected) {
        if (!mismatches) Serial.printf("LCD mismatch x=%d y=%d got=%04x expected=%04x\n", x, y, actual, expected);
        ++mismatches;
      }
      hash = framebench::hash(hash, actual);
    }
    if (y % 48 == 0) delay(1);
  }
  return true;
}

bool pump(View &view) {
  uint32_t start = millis();
  do {
    Status status = view.tick(millis());
    if (status != Status::Ok && status != Status::Busy) return false;
    if (!view.dirty() && !view.refreshing()) return true;
    yield();
  } while (millis() - start < 5000);
  return false;
}
// The P4 ECO1 DPI driver reports the end of a GDMA scan of the whole buffer.
// The first edge after submission may still belong to a partly updated scan.
// The interval between the first and second edges is a complete scan of the
// submitted image. Polling latency does not enter the ISR timestamps.
bool waitFullScan(uint32_t sequence,uint32_t submitted,uint32_t &first,uint32_t &second) {
  unsigned count=0;
  const int64_t started=esp_timer_get_time();
  while(esp_timer_get_time()-started<250000) {
    if(scanStats.frames()==sequence){delay(1);continue;}
    uint32_t edge;
    if(!scanStats.timestamp(++sequence,edge))return false;
    if(int32_t(edge-submitted)<0)continue;
    if(count++){second=edge;return true;}
    first=edge;
  }
  return false;
}
} // namespace panel_benchmark

void runPanelBenchmark(bool software) {
  using namespace panel_benchmark;
  if (!begin()) { Serial.printf("FAIL %s begin\n",testName); return; }
  PanelPng softwareDecoder;
  View view(display, width * 16);
  if(software && !view.configureJpegDecoder(PanelPng::color,&softwareDecoder,PanelPng::mask)){
    Serial.printf("FAIL %s PNG adapter\n",testName); return;
  }
  Status status = view.mount(project);
  Serial.printf("LCD_MOUNT status=%u codec=%s\n", unsigned(status),software?"png":"pjpg");
  if (status != Status::Ok) { Serial.printf("FAIL %s mount\n",testName); return; }
  int64_t elapsed[6],complete[6];
  uint32_t firstHash = 0;
  bool passed = true;
  for (int pass = 0; pass < 6; ++pass) {
#if NICE_GFX_PJPG_BENCH_P4_LCD
    // Invalidate an observable background pixel outside the timed region.
    // A stale frame from an earlier pass must fail the full-frame comparison.
    constexpr uint16_t sentinel=leftBackground ^ 0xffff;
    display.drawPixel(0,0,sentinel);
    const auto scan=scanPixels();
    if(!scan.valid() || pixelAt(scan,0,0)!=sentinel){Serial.println("FAIL P4_PANEL sentinel");return;}
#endif
    if (pass) view.invalidate();
    auto before = view.jpegMediaStats();
    const unsigned pngBefore=softwareDecoder.decoded;
    uint32_t scans = scanStats.frames();
    uint64_t cpu = copyStats.cpuPixels, ppa = copyStats.ppaPixels;
    int64_t start = esp_timer_get_time();
    if (!pump(view)) { Serial.printf("FAIL %s render\n",testName); return; }
    const uint32_t seq = scanStats.frames();
    const int64_t submitted = esp_timer_get_time();
    elapsed[pass] = submitted - start;
    auto after = view.jpegMediaStats();
    uint32_t firstEdge=0,secondEdge=0;
    if(!waitFullScan(seq,uint32_t(submitted),firstEdge,secondEdge)){
      Serial.printf("FAIL %s missing_scan_event\n",testName);return;
    }
    const uint32_t scanWait = secondEdge-uint32_t(submitted);
    complete[pass]=elapsed[pass]+scanWait;
    const uint32_t scanDelta = scanStats.frames() - scans;
    uint32_t hash = 0;
    unsigned bad = 0;
    bool read = verify(hash, bad,software);
    if (!pass) firstHash = hash;
    uint64_t calls = after.hardwareDecodeCalls - before.hardwareDecodeCalls;
    uint64_t retries = after.directFlashFallbacks - before.directFlashFallbacks;
    passed &= read && !bad && hash == firstHash && calls == ((software || pass) ? 0u : 4u) + retries
              && softwareDecoder.decoded-pngBefore == (software && !pass ? 2u : 0u);
    Serial.printf("LCD_FRAME pass=%d tick_to_ready_us=%lld scan_wait_us=%u total_us=%lld first_edge_after_submit_us=%u full_scan_us=%u hw_calls=%llu cache_hits=%llu scan_delta=%u scan_period_us=%u "
                  "cpu_copy_pixels=%llu ppa_copy_pixels=%llu scanbuf_pixels=%u mismatches=%u hash=%08lx\n",
                  pass, (long long)elapsed[pass], scanWait, (long long)complete[pass], firstEdge-uint32_t(submitted), secondEdge-firstEdge,
                  (unsigned long long)calls, (unsigned long long)(after.cacheHits - before.cacheHits), scanDelta, scanStats.periodMicros(),
                  (unsigned long long)(copyStats.cpuPixels - cpu), (unsigned long long)(copyStats.ppaPixels - ppa), read ? unsigned(width * height) : 0, bad, (unsigned long)hash);
  }
  std::sort(elapsed + 1, elapsed + 6);
  std::sort(complete + 1, complete + 6);
  Serial.printf("LCD_RESULT cold_us=%lld warm_p50_us=%lld cold_total_us=%lld warm_total_p50_us=%lld\n",
                (long long)elapsed[0], (long long)elapsed[3], (long long)complete[0], (long long)complete[3]);
  Serial.printf("%s %s\n",passed?"PASS":"FAIL",testName);
}

#if NICE_GFX_PJPG_REDRAW_AB
namespace panel_benchmark {
constexpr unsigned redrawPairs = 16;
uint32_t profileClock() { return uint32_t(esp_timer_get_time()); }

// A/B for each pair starts at the same offset in a scan. Sweep the offsets to
// avoid converting a single crossed scan boundary into a general LCD gain.
bool startAtPhase(unsigned slot, uint32_t &edge) {
  const uint32_t sequence = scanStats.frames();
  const uint32_t deadline = millis() + 150;
  while (scanStats.frames() == sequence) {
    if (int32_t(millis() - deadline) >= 0) return false;
    delay(1);
  }
  if (!scanStats.timestamp(sequence + 1, edge)) return false;
  const uint32_t period = scanStats.periodMicros();
  if (!period) return false;
  const uint32_t target = edge + period + period * (2 * slot + 1) / (redrawPairs * 2);
  while (int32_t(target - profileClock()) > 2500) delay(1);
  while (int32_t(target - profileClock()) > 0) {}
  return scanStats.timestamp(scanStats.frames(), edge);
}

bool measureRedraw(View &view, unsigned pair, bool fast, bool warm, uint32_t &referenceHash) {
  detail::setPjpgScaledRowsEnabled(fast);
  if (warm) view.invalidate();
#if NICE_GFX_PJPG_BENCH_P4_LCD
  auto previous = scanPixels();
  if (!previous.valid()) return false;
  // Corrupt background and both visible assets outside the timer.
  for (auto p : {std::pair<int,int>{0, 0}, {240, 200}, {240, 600}}) {
    const uint16_t sentinel = pixelAt(previous, p.first, p.second) ^ 0xffff;
    display.drawPixel(p.first, p.second, sentinel);
    if (pixelAt(previous, p.first, p.second) != sentinel) return false;
  }
#endif
  view.resetRuntimeStats();
  const auto before = view.jpegMediaStats();
  const auto video = copyStats;
  uint32_t edge = 0;
  const unsigned slot = pair * 7 % redrawPairs;
  if (!startAtPhase(slot, edge)) return false;
  const uint32_t start = profileClock();
  if (!pump(view)) return false;
  const uint32_t submitted = profileClock();
  const uint32_t sequence = scanStats.frames();
  uint32_t first = 0, second = 0;
  // Include an edge between the submission timestamp and the sequence load.
  if (!waitFullScan(sequence - 1, submitted, first, second)) return false;
  const auto after = view.jpegMediaStats();
  const auto &timing = view.runtimeStats();
  const uint32_t rows = detail::pjpgScaledFastRows();
  const auto calls = after.hardwareDecodeCalls - before.hardwareDecodeCalls;
  const auto retries = after.directFlashFallbacks - before.directFlashFallbacks;
  uint32_t hash = 0;
  unsigned mismatches = 0;
  const bool read = verify(hash, mismatches, false);
  if (!referenceHash) referenceHash = hash;
  Serial.printf("REDRAW pair=%u mode=%s warm=%u slot=%u phase_us=%u render_us=%llu media_us=%llu submit_work_us=%llu "
                "to_submit_us=%u scan_wait_us=%u total_us=%u scan_period_us=%u first_edge_us=%u fast_rows=%u decodes=%llu "
                "mapped_px=%llu mapped_transfers=%u cpu_copy_px=%llu ppa_copy_px=%llu gdma_copy_px=%llu dma2d_copy_px=%llu sync_us=%llu sync_calls=%u sync_bytes=%llu pixels=%u mismatches=%u hash=%08lx\n",
                pair, fast ? "new" : "old", unsigned(warm), slot, start - edge,
                (unsigned long long)timing.renderMicros, (unsigned long long)timing.nodeKindPaintMicros[unsigned(Kind::Media)],
                (unsigned long long)timing.submitMicros, submitted - start, second - submitted, second - start,
                second - first, first - submitted, rows, (unsigned long long)calls,
                (unsigned long long)(copyStats.mappedPixels - video.mappedPixels), copyStats.mappedTransfers - video.mappedTransfers,
                (unsigned long long)(copyStats.cpuPixels - video.cpuPixels), (unsigned long long)(copyStats.ppaPixels - video.ppaPixels),
                (unsigned long long)(copyStats.gdmaPixels - video.gdmaPixels), (unsigned long long)(copyStats.dma2dCopyPixels - video.dma2dCopyPixels),
                (unsigned long long)(copyStats.framebufferSyncMicros - video.framebufferSyncMicros),
                copyStats.cacheSyncCalls - video.cacheSyncCalls, (unsigned long long)(copyStats.cacheSyncBytes - video.cacheSyncBytes),
                read ? unsigned(width * height) : 0, mismatches, (unsigned long)hash);
  return read && !mismatches && hash == referenceHash && (fast ? rows > 0 : rows == 0) &&
         calls == (warm ? 0u : 4u) + retries && (!warm || retries == 0);
}
} // namespace panel_benchmark

void runScaledRedrawBenchmark() {
  using namespace panel_benchmark;
  bool passed = begin();
  uint32_t referenceHash = 0;
  Serial.printf("REDRAW_BEGIN board=%s pairs=%u\n", board, redrawPairs);
  for (unsigned pair = 0; passed && pair < redrawPairs; ++pair) {
    for (unsigned order = 0; passed && order < 2; ++order) {
      const bool fast = ((pair + order) & 1u) != 0;
      View view(display, width * 16);
      view.setProfilingClock(profileClock);
      passed = view.mount(project) == Status::Ok &&
               measureRedraw(view, pair, fast, false, referenceHash) &&
               measureRedraw(view, pair, fast, true, referenceHash);
    }
  }
  detail::setPjpgScaledRowsEnabled(true);
  Serial.printf("%s SCALED_REDRAW\n", passed ? "PASS" : "FAIL");
}
#endif

// Binary capture on demand. Each little-endian pair describes a run length and
// native RGB565 value in raster order. A zero-length pair terminates the frame.
void dumpPanelFrame() {
  using namespace panel_benchmark;
  auto scan = scanPixels();
  if (!scan.valid() || scan.width != width || scan.height != height) { Serial.println("NO_SCANBUF"); return; }
  Serial.printf("RGB565_RLE %d %d\n",width,height);
  uint16_t run = 0, color = 0;
  auto emit = [&]() {
    const uint8_t pair[] = {uint8_t(run), uint8_t(run >> 8), uint8_t(color), uint8_t(color >> 8)};
    Serial.write(pair, sizeof(pair));
  };
  for (int y = 0; y < height; ++y) for (int x = 0; x < width; ++x) {
    uint16_t next = pixelAt(scan, x, y);
    if (run && (color != next || run == UINT16_MAX)) { emit(); run = 0; }
    color = next;
    ++run;
  }
  if (run) emit();
  run = color = 0;
  emit();
  Serial.flush();
}
