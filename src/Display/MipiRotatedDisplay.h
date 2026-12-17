#pragma once
#include "VideoDisplay.h"
#include "../Platform/ESP32/Video/Esp32MipiRotation.h"
#if defined(CONFIG_IDF_TARGET_ESP32P4) && SOC_MIPI_DSI_SUPPORTED && SOC_PPA_SUPPORTED
namespace nice_gfx { namespace detail {
template<uint16_t Width,uint16_t Height,uint8_t Rotation>
class MipiRotatedPanel:public VideoPanel<Width,Height>{
 public:
  MipiRotatedPanel(Transport &bus,int reset=-1,PanelOptions options=PanelOptions())
    :VideoPanel<Width,Height>(bus,reset,options){}
  MipiRotatedPanel(Esp32MipiRotation &bus,int reset=-1,PanelOptions options=PanelOptions())
    :VideoPanel<Width,Height>(bus,reset,options),rotated_(&bus){}
  bool supportsVerticalScrollComposition() const override { return rotated_ && this->ready(); }
  Status composeVerticalScrollFrame(const VerticalScrollComposition &job) override {
    return rotated_ && this->frameOpen() ? rotated_->composeVerticalScrollFrame(job) : Status::Unsupported;
  }
  Status begin() override {
    initializing_=true;
    const Status status=VideoPanel<Width,Height>::begin();
    initializing_=false;
    return status;
  }
  Status setRotation(uint8_t r) override {
    if(initializing_) return Status::Ok;
    if(!rotated_)return r==Rotation?Status::Ok:Status::Unsupported;
    if(this->frameOpen())return Status::Busy;
    return rotated_->selectOrientation(r);
  }
  uint8_t rotation()const override{return rotated_?rotated_->orientation():Rotation;}
  uint16_t width()const override{return ((rotation()^Rotation)&1)?Height:Width;}
  uint16_t height()const override{return ((rotation()^Rotation)&1)?Width:Height;}
 private:
  bool initializing_=false;
  Esp32MipiRotation *rotated_=nullptr;
};
}
// Clockwise transform from the logical canvas to the physical panel.
enum MipiOrientation : uint8_t { MipiNative=0, MipiClockwise90=1, MipiClockwise180=2, MipiClockwise270=3 };

template<uint16_t Width,uint16_t Height,uint8_t Rotation>
struct MipiCoordinates {
  static_assert(Rotation<=3,"MIPI orientation must be a quarter turn");
  static constexpr uint16_t logicalWidth=(Rotation&1)?Height:Width;
  static constexpr uint16_t logicalHeight=(Rotation&1)?Width:Height;
  static void touch(uint16_t px,uint16_t py,uint16_t &x,uint16_t &y){
    x=Rotation==0?px:Rotation==1?py:Rotation==2?Width-1-px:Height-1-py;
    y=Rotation==0?py:Rotation==1?Width-1-px:Rotation==2?Height-1-py:px;
  }
};
template<VideoController Controller,uint16_t NativeWidth,uint16_t NativeHeight,uint8_t Rotation=1>
class MipiRotatedDisplay:public OwnedDisplay<Esp32MipiRotation,detail::MipiRotatedPanel<(Rotation&1)?NativeHeight:NativeWidth,(Rotation&1)?NativeWidth:NativeHeight,Rotation>>{
  static_assert(Rotation<=3,"MIPI orientation must be a quarter turn");
  using Base=OwnedDisplay<Esp32MipiRotation,detail::MipiRotatedPanel<(Rotation&1)?NativeHeight:NativeWidth,(Rotation&1)?NativeWidth:NativeHeight,Rotation>>;
  static MipiConfig config(MipiConfig value){value.controller=Controller;return value;}
 public:
  explicit MipiRotatedDisplay(const MipiConfig &value)
    :Base(detail::videoOptions((Rotation&1)?NativeHeight:NativeWidth,(Rotation&1)?NativeWidth:NativeHeight),-1,config(value),Rotation){}
};
} // namespace nice_gfx
#endif
