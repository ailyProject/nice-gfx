#if defined(ESP32) || defined(ARDUINO_ARCH_ESP32) || defined(ESP_PLATFORM)
#include "Esp32Video.h"
#if SOC_MIPI_DSI_SUPPORTED
#include "../../../Drivers/Display/Video/VideoControllers.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "freertos/task.h"
#if defined(CONFIG_IDF_TARGET_ESP32P4)
#include "esp_private/esp_cache_private.h"
#include "esp_chip_info.h"
#include "esp_memory_utils.h"
#include "../Acceleration/Rgb565Dma2dCopy.h"
#endif

namespace nice_gfx {
bool IRAM_ATTR VideoTransport::dpiDone(esp_lcd_panel_handle_t,
                                      esp_lcd_dpi_panel_event_data_t *, void *context) {
  return complete(static_cast<VideoTransport*>(context)->completed_);
}
#if defined(CONFIG_IDF_TARGET_ESP32P4)
bool IRAM_ATTR VideoTransport::dpiFrameDone(esp_lcd_panel_handle_t,
                                         esp_lcd_dpi_panel_event_data_t *,void *context){
  auto &s=*static_cast<VideoTransport*>(context);
  if(!s.mipiAtomic_)return false;
  const int core=xPortGetCoreID();
  const int previous=s.mipiInterruptCore_.load(std::memory_order_relaxed);
  if(previous==-1)s.mipiInterruptCore_.store(core,std::memory_order_release);
  else if(previous!=core)s.mipiInterruptCore_.store(-2,std::memory_order_release);
  // Count every SDK DMA-restart completion, not only callbacks while armed.
  // The producer samples this sequence AFTER draw_bitmap changes cur_fb_index.
  const uint32_t sequence=s.mipiFrameSequence_.load(std::memory_order_relaxed)+1;
  s.mipiDmaMicros_[sequence%MipiDmaHistory].store(uint32_t(esp_timer_get_time()),std::memory_order_relaxed);
  s.mipiFrameSequence_.store(sequence,std::memory_order_release);
  return s.mipiFrameFence_?complete(s.mipiFrameFence_):false;
}
#endif
bool IRAM_ATTR VideoTransport::dpiVsync(esp_lcd_panel_handle_t,
                                      esp_lcd_dpi_panel_event_data_t *, void *context) {
#if SOC_LCD_RGB_SUPPORTED
  auto &s=*static_cast<VideoTransport*>(context);
  const uint32_t now=uint32_t(esp_timer_get_time());
  if(s.scanStats_)s.scanStats_->record(s.lastVsync_?uint32_t(now-s.lastVsync_):0,now);
  s.lastVsync_=now;
#endif
  return false;
}

#if defined(CONFIG_IDF_TARGET_ESP32P4)
PixelView VideoTransport::presentedPixels() const {
#if NICE_GFX_P4_ASYNC_MIPI_FRAMES
  if(mipiPresentationBound_){
    if(!mipiPresentationTask()||mipiAtomicFailure_!=Status::Ok)return {nullptr,0};
    const uint8_t index=mipiPresentationSelected()?mipiPresentation_.pending():mipiPresentation_.front();
    return {mipiFrames_[index],rasterWidth(),rasterHeight()};
  }
#endif
  if(!mipiAtomic_||mipiAtomicPending_||swapRedBlue_||mipiAtomicFailure_!=Status::Ok||
     mipiFront_>=2||!mipiFrames_[mipiFront_])return {nullptr,0};
#if NICE_GFX_P4_NATIVE_PRESENTATION_AVAILABLE
  if(mipiPresentationBound_)return {nullptr,0};
#endif
  return {mipiFrames_[mipiFront_],rasterWidth(),rasterHeight()};
}

PixelView VideoTransport::previousAtomicRgbPixels() const {
#if NICE_GFX_P4_ASYNC_MIPI_FRAMES
  if(mipiPresentationBound_){
    if(!validMipiDrawing(mipiDrawingLease_))return {nullptr,0};
    return {mipiFrames_[mipiDrawingLease_.source],rasterWidth(),rasterHeight()};
  }
#endif
  return mipiAtomicOpen_?presentedPixels():PixelView{nullptr,0};
}
#endif

MipiConfig::MipiConfig() {
  dbi.lcd_cmd_bits = dbi.lcd_param_bits = 8;
#if !defined(ESP_COLOR_FOURCC_RGB16)
  dpi.pixel_format = LCD_COLOR_PIXEL_FORMAT_RGB565;
#endif
  dpi.in_color_format = dpi.out_color_format = LCD_COLOR_FMT_RGB565;
  dpi.dpi_clk_src = MIPI_DSI_DPI_CLK_SRC_DEFAULT;
}
Status Esp32Mipi::begin() {
  if (rasterReady()) return wait();
  const Status cleaned = shutdown();
  if (cleaned != Status::Ok) return cleaned;
  const auto *profile = videoControllerProfile(config_.controller, VideoInterface::MIPI);
  if (!profile || !profile->supportsMipi) return fail(Status::Unsupported);
  if (config_.panel.rgb_ele_order == LCD_RGB_ELEMENT_ORDER_BGR && !profile->colorOrderSupported)
    return fail(Status::Unsupported);
  // ST77922 has one physical data pair. Keep its explicit-one-lane contract;
  // SDK zero would otherwise select two lanes, contrary to that hardware.
  if (config_.controller == VideoController::ST77922 && config_.dsi.num_data_lanes != 1)
    return fail(Status::InvalidArgument);
  const unsigned lanes = config_.dsi.num_data_lanes ? config_.dsi.num_data_lanes : profile->defaultLanes;
  if (config_.reset < -1 || (config_.reset >= 0 && !validOutputPin(config_.reset)) ||
      lanes > 2 || !(profile->laneMask & (1U << lanes)) ||
      config_.dbi.lcd_cmd_bits != 8 || config_.dbi.lcd_param_bits != 8 ||
      (config_.panel.rgb_ele_order != LCD_RGB_ELEMENT_ORDER_RGB && config_.panel.rgb_ele_order != LCD_RGB_ELEMENT_ORDER_BGR) ||
      (!config_.init.commands && config_.init.count)) return fail(Status::InvalidArgument);
  if (config_.dpi.in_color_format && config_.dpi.in_color_format != LCD_COLOR_FMT_RGB565)
    return fail(Status::Unsupported);
#if defined(ESP_COLOR_FOURCC_RGB16)
  // The FourCC SDK removed pixel_format and defaults an unset input to RGB888.
  // This transport's framebuffer is RGB565, including an unset input format.
  config_.dpi.in_color_format = LCD_COLOR_FMT_RGB565;
#else
  if (!config_.dpi.in_color_format && config_.dpi.pixel_format != LCD_COLOR_PIXEL_FORMAT_RGB565)
    return fail(Status::Unsupported);
#endif
  const auto output = config_.dpi.out_color_format ? config_.dpi.out_color_format : LCD_COLOR_FMT_RGB565;
  unsigned bits;
  switch (output) {
    case LCD_COLOR_FMT_RGB565: bits = 16; break;
#if !defined(ESP_COLOR_FOURCC_RGB16)
    case LCD_COLOR_FMT_RGB666: bits = 18; break;
#endif
    case LCD_COLOR_FMT_RGB888: bits = 24; break;
    default: return fail(Status::Unsupported);
  }
  if (config_.panel.bits_per_pixel != bits) return fail(Status::InvalidArgument);
  if(config_.frameAtomic){
    // Older refresh/VSYNC callbacks do not provide the required DMA ownership
    // semantics. An atomic request must never fall back to the visible buffer.
    if (!MipiConfig::supportsFrameAtomic()) return fail(Status::Unsupported);
    if(bits!=16||config_.panel.rgb_ele_order!=LCD_RGB_ELEMENT_ORDER_RGB)
      return fail(Status::Unsupported);
#if NICE_GFX_P4_NATIVE_PRESENTATION_AVAILABLE
    const bool triple=(!NICE_GFX_P4_ASYNC_MIPI_FRAMES||config_.dpi.num_fbs==3)&&
      config_.dpi.video_timing.h_size%32==0&&
      xPortGetCoreID()==1&&xTaskGetCoreID(nullptr)==1;
    config_.dpi.num_fbs=ownsTripleScanout()||triple?3:2;
    config_.useFramebuffer=true;
#else
    config_.dpi.num_fbs=ownsTripleScanout()?3:2;config_.useFramebuffer=true;
#endif
  }
  if (!(profile->mipiBitsMask & (1UL << bits))) return fail(Status::Unsupported);
#if !NICE_GFX_SDK_MIN_REV_AT_LEAST(300)
  if (bits != 16) return fail(Status::Unsupported);
#endif
  if (!config_.dpi.video_timing.h_size || !config_.dpi.video_timing.v_size ||
      config_.dpi.video_timing.h_size > INT16_MAX || config_.dpi.video_timing.v_size > INT16_MAX ||
      !(config_.dpi.dpi_clock_freq_mhz > 0 && config_.dpi.dpi_clock_freq_mhz < 1000000.0f) ||
      !(config_.dsi.lane_bit_rate_mbps > 0 && config_.dsi.lane_bit_rate_mbps < 1000000.0f))
    return fail(Status::InvalidArgument);
  config_.dsi.num_data_lanes = lanes;
  esp_err_t error;
  if (config_.acquireLdo) {
    esp_ldo_channel_handle_t handle = nullptr;
    error = esp_ldo_acquire_channel(&config_.ldo, &handle);
    if (error != ESP_OK) return fail(error);
    ldo_ = handle;
  }
  esp_lcd_dsi_bus_handle_t bus = nullptr;
  error = esp_lcd_new_dsi_bus(&config_.dsi, &bus);
  if (error != ESP_OK) return fail(error);
  dsiBus_ = bus;
  esp_lcd_panel_io_handle_t createdIo = nullptr;
  error = esp_lcd_new_panel_io_dbi(bus, &config_.dbi, &createdIo);
  if (error != ESP_OK) return fail(error);
  io_ = createdIo;
  esp_lcd_panel_handle_t created = nullptr;
#if defined(CONFIG_IDF_TARGET_ESP32P4)
  mipiInitCore_=xPortGetCoreID();
#endif
  error = esp_lcd_new_panel_dpi(bus, &config_.dpi, &created);
#if NICE_GFX_P4_NATIVE_PRESENTATION_AVAILABLE
  // Only constructor NoMemory can retry. No DPI init or user callback has run.
  if(error==ESP_ERR_NO_MEM&&config_.dpi.num_fbs==3&&!ownsTripleScanout()){
    config_.dpi.num_fbs=2;created=nullptr;
    error=esp_lcd_new_panel_dpi(bus,&config_.dpi,&created);
  }
#endif
  if (error != ESP_OK) return fail(error);
  if (!created) return fail(Status::Busy);
  panel_ = created;
#if defined(CONFIG_IDF_TARGET_ESP32P4)
  mipiDirectSdkDpi_=true; // Created above by esp_lcd_new_panel_dpi, never an external/vendor panel.
#endif
#if SOC_LCD_RGB_SUPPORTED
  copyStats_=config_.copyStats;scanStats_=config_.scanStats;lastVsync_=0;
  if(copyStats_){
    *copyStats_=VideoCopyStats{};
    copyStats_->presentationContext=this;
    copyStats_->presentationSequenceReader=+[](const void *context){return static_cast<const VideoTransport*>(context)->presentationSequence();};
    copyStats_->presentationTimestampReader=+[](const void *context,uint32_t sequence,uint32_t &micros){return static_cast<const VideoTransport*>(context)->presentationTimestamp(sequence,micros);};
  }
  if(scanStats_)scanStats_->reset();
#endif
#if defined(CONFIG_IDF_TARGET_ESP32P4)
  if(config_.frameAtomic){
    void *front=nullptr,*back=nullptr;
#if NICE_GFX_P4_NATIVE_PRESENTATION_AVAILABLE
    void *third=nullptr;
    error=config_.dpi.num_fbs==3?esp_lcd_dpi_panel_get_frame_buffer(panel_,3,&front,&back,&third):
      esp_lcd_dpi_panel_get_frame_buffer(panel_,2,&front,&back);
    mipiSdkFramebufferCount_=uint8_t(config_.dpi.num_fbs);
    if(config_.dpi.num_fbs==3&&(!third||third==front||third==back))return fail(Status::InvalidArgument);
    mipiFrames_[2]=static_cast<uint16_t*>(third);
#else
    error=esp_lcd_dpi_panel_get_frame_buffer(panel_,2,&front,&back);
#endif
    if(error!=ESP_OK)return fail(error);
    if(!front||!back||front==back)return fail(Status::InvalidArgument);
    mipiFrameFence_=xSemaphoreCreateBinary();if(!mipiFrameFence_)return fail(Status::NoMemory);
    mipiFrames_[0]=static_cast<uint16_t*>(front);mipiFrames_[1]=static_cast<uint16_t*>(back);
    // The IDF panel starts scanout from its fb0. fb1 is our first draw target.
    resetRetainedRepaintCertificates();mipiFront_=0;rgbFramebuffer_=mipiFrames_[1];mipiAtomic_=true;
    mipiAtomicOpen_=mipiAtomicExplicit_=mipiAtomicPending_=false;
    mipiAtomicFailure_=Status::Ok;mipiFrameSequence_.store(0,std::memory_order_relaxed);
#if SOC_LCD_RGB_SUPPORTED
#if NICE_GFX_P4_NATIVE_PRESENTATION_AVAILABLE
    if(copyStats_)copyStats_->framebufferCount=mipiSdkFramebufferCount_;
#else
    if(copyStats_)copyStats_->framebufferCount=2;
#endif
#endif
  }
#endif
  const Status initialized = initializeHardware(config_.controller, config_.panel, config_.init, config_.reset,
    config_.dpi.video_timing.h_size, config_.dpi.video_timing.v_size, lanes,
    config_.displayOnInit, false);
  if(initialized==Status::Ok && config_.useFramebuffer && bits==16 && config_.dpi.num_fbs<=1){
    void *frame=nullptr;
    if(esp_lcd_dpi_panel_get_frame_buffer(panel_,1,&frame)==ESP_OK)
      rgbFramebuffer_=static_cast<uint16_t*>(frame);
  }
#if defined(CONFIG_IDF_TARGET_ESP32P4)
  if(initialized==Status::Ok&&rgbFramebuffer_){
#if NICE_GFX_DETAIL_RGB565_DMA2D && NICE_GFX_P4_DMA2D_COPY
    if(config_.useDma2d&&config_.useGdma&&config_.usePpa&&!mipiAtomic_&&config_.dpi.num_fbs<=1){
      esp_chip_info_t chip;
      esp_chip_info(&chip);
      mipiCopyDma2d_=chip.revision==103; // P4 ECO 1.3, validated with IDF 5.5.5.
    }
#endif
#if NICE_GFX_P4_MIPI_NO_PPA_FULL_INHERIT
    mipiPpaConfigured_=config_.usePpa;
#endif
    if(esp_cache_get_alignment(MALLOC_CAP_SPIRAM,&ppaCacheLine_)!=ESP_OK)ppaCacheLine_=0;
#if NICE_GFX_P4_NATIVE_PRESENTATION_AVAILABLE
    if(config_.frameAtomic&&mipiSdkFramebufferCount_==3&&!ownsTripleScanout()){
      const size_t bytes=rasterWidth()*rasterHeight()*2;
      for(auto*frame:mipiFrames_){const uintptr_t address=reinterpret_cast<uintptr_t>(frame);
        if(!frame||!bytes||address%64||address>UINTPTR_MAX-(bytes-1)||!esp_ptr_external_ram(frame)||
          !esp_ptr_external_ram(reinterpret_cast<void*>(address+bytes-1)))return fail(Status::InvalidArgument);}
      mipiPresentationOwner_=detail::nextNativePresentationOwner();
      if(!mipiPresentationOwner_||mipiPresentation_.bind(mipiPresentationOwner_,mipiFrames_,rasterWidth(),rasterHeight(),rasterWidth())!=Status::Ok)
        return fail(Status::IoError);
      mipiPresentationTask_=xTaskGetCurrentTaskHandle();mipiPresentationBound_=true;
#if NICE_GFX_P4_ASYNC_MIPI_FRAMES && SOC_LCD_RGB_SUPPORTED
      if(copyStats_)copyStats_->pipelinedFramebuffers=true;
#endif
    }
#endif
    deferAtomicWriteback_ = config_.batchWrites && mipiAtomic_;
    if(config_.batchWrites && !mipiAtomic_){
      mipiDirty_=static_cast<MipiDirtySpan*>(heap_caps_malloc(rasterHeight()*sizeof(MipiDirtySpan),MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT));
      if(mipiDirty_)for(size_t row=0;row<rasterHeight();++row)mipiDirty_[row]={uint16_t(rasterWidth()),0};
      mipiDirtyTop_=rasterHeight();mipiDirtyBottom_=0;
    }
#if SOC_PPA_SUPPORTED
    if(config_.usePpa&&ppaCacheLine_){
      ppa_client_config_t client={};client.oper_type=PPA_OPERATION_SRM;client.max_pending_trans_num=1;
      if(ppa_register_client(&client,&ppaCopy_)!=ESP_OK)ppaCopy_=nullptr;
      client.oper_type=PPA_OPERATION_FILL;
      if(ppa_register_client(&client,&ppaFill_)!=ESP_OK)ppaFill_=nullptr;
      if(copyStats_){copyStats_->ppaReady=ppaCopy_!=nullptr;copyStats_->ppaFillReady=ppaFill_!=nullptr;}
#if NICE_GFX_P4_MIPI_PARTIAL_INHERIT_PPA && NICE_GFX_P4_RENDER_SDK_SUPPORTED
      if(mipiAtomic_){
        mipiPartialInheritDone_=xSemaphoreCreateBinary();
        if(mipiPartialInheritDone_){
          ppa_client_config_t inheritance={};inheritance.oper_type=PPA_OPERATION_SRM;inheritance.max_pending_trans_num=1;
          if(ppa_register_client(&inheritance,&mipiPartialInheritPpa_)!=ESP_OK)mipiPartialInheritPpa_=nullptr;
          if(mipiPartialInheritPpa_){
            ppa_event_callbacks_t callbacks={};callbacks.on_trans_done=partialInheritPpaDone;
            if(ppa_client_register_event_callbacks(mipiPartialInheritPpa_,&callbacks)!=ESP_OK){
              const auto removed=ppa_unregister_client(mipiPartialInheritPpa_);
              if(removed!=ESP_OK)return fail(removed);mipiPartialInheritPpa_=nullptr;
            }
          }
          if(!mipiPartialInheritPpa_){vSemaphoreDelete(mipiPartialInheritDone_);mipiPartialInheritDone_=nullptr;}
        }
        if(copyStats_)copyStats_->partialInheritPpaReady=mipiPartialInheritPpa_!=nullptr;
      }
#endif
    }
#endif
    if(copyStats_){copyStats_->fullInheritGdmaReady=false;
      copyStats_->fullInheritGdmaInstallError=ESP_ERR_NOT_SUPPORTED;
      copyStats_->fullInheritGdmaBurstBytes=64;copyStats_->fullInheritGdmaCacheLineBytes=uint16_t(ppaCacheLine_);}
    if(config_.useGdma&&ppaCacheLine_){
      mipiGdmaDone_=xSemaphoreCreateBinary();
      esp_err_t installed=mipiGdmaDone_?ESP_OK:ESP_ERR_NO_MEM;
      if(mipiGdmaDone_){
        // Reuse one engine/channel pair; do not compete for a second AXI pair.
        // Match the SDK framebuffer cache alignment.
        async_memcpy_config_t dma={};dma.backlog=1;dma.dma_burst_size=64;
        installed=esp_async_memcpy_install_gdma_axi(&dma,&mipiGdma_);
        if(installed!=ESP_OK){vSemaphoreDelete(mipiGdmaDone_);mipiGdmaDone_=nullptr;mipiGdma_=nullptr;}
      }
      if(copyStats_){copyStats_->gdmaReady=mipiGdma_!=nullptr;
        copyStats_->fullInheritGdmaReady=mipiGdma_&&mipiGdmaDone_;
        copyStats_->fullInheritGdmaInstallError=int32_t(installed);}
    }
  }
#endif
  return initialized;
}
TransportInfo Esp32Mipi::info() const {
  TransportInfo result;
  result.frequency = uint32_t(config_.dpi.dpi_clock_freq_mhz * 1000000.0f);
  const auto *profile = videoControllerProfile(config_.controller, VideoInterface::MIPI);
  result.lanes = config_.dsi.num_data_lanes ? config_.dsi.num_data_lanes : profile ? profile->defaultLanes : 0;
  return result;
}
} // namespace nice_gfx
#endif
#endif
