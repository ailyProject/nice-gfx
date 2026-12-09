#pragma once
#include "I2cTouch.h"
namespace nice_gfx {
class Gt911 : public I2cTouch {
 public:
  static constexpr uint8_t MaxContacts = 5;
  struct Contact { uint16_t x=0,y=0,pressure=0; uint8_t id=0; };
  struct Frame {
    static constexpr bool ExplicitRelease = true;
    Contact contacts[MaxContacts]; uint8_t count=0; bool ready=false;
  };
  Gt911(TouchI2cBus &bus, uint16_t w, uint16_t h, uint8_t address = 0x5D)
      : I2cTouch(bus, w, h, address) {}
  bool read(RawTouch &out, uint16_t = 0) override {
    Frame frame;if(!readFrame(frame))return false;
    const auto &first=frame.contacts[0];
    out.x=first.x;out.y=first.y;out.pressure=first.pressure?first.pressure:1;
    return true;
  }
  // Read/ACK one complete report. No new ready bit retains the prior contacts
  // with ready=false; a ready zero-contact report explicitly releases them.
  // The bool remains pressed/released, so existing scalar callers stay valid.
  bool readFrame(Frame &out) {
    if (!startRead()) return false;
    uint8_t flags;
    if (!reg16(0x814E, &flags, 1)) { last_={};return false; }
    // The ready bit signals a new report; its absence is not a release.
    if (!(flags & 0x80)) { out=last_;out.ready=false;return out.count!=0; }
    Frame next;
    if (!readReadyReport(flags & 15, next)) {
      last_ = {};
      return false;
    }
    if (next.ready) last_ = next;
    out = next;
    return out.count != 0;
  }
  bool getTouchFrame(Frame &out,uint16_t width,uint16_t height,uint8_t rotation=0){
    if(!width||!height||rotation>7){status_=Status::InvalidArgument;return false;}
    Frame frame;const bool pressed=readFrame(frame);
    if(status_!=Status::Ok)return false;
    for(uint8_t i=0;i<frame.count;++i)if(!calibration_.convert(frame.contacts[i].x,frame.contacts[i].y,width,height,rotation)){
      status_=Status::InvalidArgument;return false;
    }
    out=frame;return pressed;
  }
 protected:
  Status initialize() override {
    last_={};
    if (address_ != 0x5D && address_ != 0x14) return Status::InvalidArgument;
    return bus_.reset(10, 50, address_ == 0x14 ? 1 : 0);
  }
 private:
  bool readReadyReport(uint8_t count, Frame &next) {
    uint8_t points[MaxContacts * 8];
    if (count && count <= MaxContacts) reg16(0x814F, points, size_t(count) * 8);
    const Status readStatus = status_;
    // Acknowledge each ready report once, including malformed reports.
    if (!write16(0x814E, 0)) return false;
    if (readStatus != Status::Ok) { status_ = readStatus; return false; }
    if (count > MaxContacts) return badPacket();

    bool hasMeasurement = false;
    uint16_t seenIds = 0;
    for (uint8_t i = 0; i < count; ++i) {
      const uint8_t *p = points + size_t(i) * 8;
      const uint8_t id = p[0] & 15;
      const uint16_t bit = uint16_t(1u << id);
      const uint16_t x = uint16_t(p[1] | (p[2] << 8));
      const uint16_t y = uint16_t(p[3] | (p[4] << 8));
      const uint16_t area = uint16_t(p[5] | (p[6] << 8));
      if ((seenIds & bit) || x >= width_ || y >= height_) return badPacket();
      seenIds |= bit;
      if (x || y || area) {
        next.contacts[next.count++] = {x, y, area, id};
        hasMeasurement = true;
      } else {
        // At lift some panels zero the payload before clearing the ID.
        // Hold this ID's position without making a new contact at the origin.
        for (uint8_t j = 0; j < last_.count; ++j) {
          if (last_.contacts[j].id == id) {
            next.contacts[next.count++] = last_.contacts[j];
            break;
          }
        }
      }
    }
    // A shorter list of known IDs retires the missing fingers even if the
    // remaining coordinates are placeholders. Unknown IDs cannot start a tap.
    const bool knownSubset = next.count == count && count < last_.count;
    if (count && !hasMeasurement && !knownSubset) {
      next = last_;
      next.ready = false;
    } else {
      next.ready = true;  // Includes the explicit zero-contact release.
    }
    return true;
  }
  Frame last_;
};

}
