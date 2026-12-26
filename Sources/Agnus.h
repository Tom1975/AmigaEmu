#pragma once
class StateArchive;
class Motherboard;

#include "Copper.h"
#include "Blitter.h"

class Agnus
{
public:
   friend class Motherboard;
   friend class Bus;

   Agnus();

   // Snapshot : gives every member
   void SyncState(StateArchive& archive);
   virtual ~Agnus();

   void Init(Motherboard* motherboard)
   {
      motherboard_ = motherboard;
      copper_.Init(motherboard_);
      blitter_.Init(motherboard_);
      
   }
   ////////////////////////////////
   // Basic actions
   void Reset();
   void Tick(bool up);
   void TickCCK(bool up);

   ////////////////////////////////
   // Signals access
   bool* GetHsync() { return &hsync_; }
   bool* GetVsync() { return &vsync_; }

   unsigned int GetHorizontalPos() {
      return horizontal_counter_;
   }
   unsigned int GetVerticalPos() {
      return line_counter_;
   }

   unsigned short GetVhpos() {
      // VHPOSR : V7..V0, H8..H1 (horizontal counter in color clocks)
      return (horizontal_counter_ & 0xFF) | ((line_counter_&0xFF)<<8);
   };
   unsigned short GetVpos() {
      return ((line_counter_ >> 8) & 0x1) | ((lof_&0x1)<<15);
   };

   void SetVHpos(unsigned short data) {
      horizontal_counter_ = (data&0xFF);
      line_counter_ = data >> 8;
   }
   void SetVpos(unsigned short data) {
      lof_ = data >> 15;
      line_counter_ = (line_counter_ & 0xFF) | ((data & 0x1) << 8);      // Only V8 is written
   }


   Copper* GetCopper() { return &copper_; }
   Blitter* GetBlitter() { return &blitter_; }

   bool WithinWindow( bool hires, bool& fetch);

protected:

   Motherboard* motherboard_;
   Copper copper_;
   Blitter blitter_;

   ////////////////////////////////
   // Various registers
   unsigned short diwstrt_ = 0;
   unsigned short diwstop_ = 0;
   unsigned short ddfstrt_;
   unsigned short ddfstop_;

   unsigned short bplxpth_[6] = {};
   unsigned short bplxptl_[6] = {};

   ////////////////////////////////
   // DISPLAY

   int horizontal_counter_;
   int line_counter_;
   int lof_;

   bool hsync_;
   bool vsync_;
   bool vblank_;
};
