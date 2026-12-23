#pragma once
class StateArchive;
class Motherboard;
#include "DMAControl.h"

///////////////////////////////////////////////////////////////////////////////
// OCS Blitter
//
// Data path from the Hardware Reference Manual (chapter 6) and Minimig agnus_blitter.v :
// - area mode : A/B barrel shifters (ascending / descending), first/last word masks on A,
//   minterms, inclusive/exclusive fill with carry, zero flag (BZERO)
// - line mode : octants, error accumulator in BLTAPT, texture (BSH), ONEDOT
//
// Each call to DmaTick() is one blitter cycle on a free even slot : it returns true when the
// cycle used the bus (fetch or write), false for an idle cycle (the CPU can use the slot).
///////////////////////////////////////////////////////////////////////////////
class Blitter
{
public:
   friend class Motherboard;
   friend class Bus;

   Blitter();
   virtual ~Blitter();

   // Snapshot : gives every member
   void SyncState(StateArchive& archive);

   //////////////////////////////////////////////
   // Init
   void Init(Motherboard* motherboard)
   {
      motherboard_ = motherboard;
      Reset();
   }
   void Reset();

   //////////////////////////////////////////////
   // Actions
   bool DmaTick();
   bool IsBusy() const { return state_ != BLT_IDLE || start_pending_; }

   //////////////////////////////////////////////
   // Blitter Register access
   void SetBltCon0(unsigned short data) { bltcon0_ = data; }
   void SetBltCon1(unsigned short data) { bltcon1_ = data; sign_ = (data & 0x40) != 0; }
   void SetBltDat(unsigned char zone, unsigned short data);
   void SetBltPt(unsigned char zone, unsigned short data);
   void SetBltMod (unsigned char zone, unsigned short data);
   void SetBltMaskA (bool low, unsigned short data);
   void SetBltSize(unsigned short data);
   void SetDmaCon(DMAControl* dmacon);

   // Register values (tests, debugger)
   unsigned int GetPointer(int channel) const { return address_[channel]; }
   unsigned short GetBltCon0() const { return bltcon0_; }
   unsigned short GetBltCon1() const { return bltcon1_; }

   // Pure data path functions
   static unsigned short Shift(bool desc, unsigned int shift, unsigned short old_data, unsigned short new_data);
   static unsigned short MinTerm(unsigned char lf, unsigned short a, unsigned short b, unsigned short c);
   static unsigned short Fill(bool inclusive, bool& carry, unsigned short data);

private:
   enum Channel { CH_A = 0, CH_B = 1, CH_C = 2, CH_D = 3, CH_IDLE = 4 };

   typedef enum {
      BLT_IDLE,
      BLT_AREA,
      BLT_LINE_1,    // error accumulator update
      BLT_LINE_2,    // channel C read
      BLT_LINE_3,    // free cycle
      BLT_LINE_4,    // channel D write, pointer / shift update
   } BlitterState;

   void Start();
   void Finish();
   bool AreaCycle();
   bool LineCycle();
   bool ComputeAreaWord();
   void NextAreaWord();
   void SetResult(unsigned short d);

   bool Use(Channel ch) const { return (bltcon0_ & (0x800 >> ch)) != 0; }
   bool Descending() const { return (bltcon1_ & 0x2) != 0; }
   bool Running() const { return (dmacon_->dmacon_ & 0x240) == 0x240; }

   Motherboard* motherboard_;
   DMAControl * dmacon_;

   BlitterState state_;
   bool start_pending_;          // BLTSIZE written, blit not started yet (waits for BLTEN)

   // Area mode : cycle sequence of one word
   Channel cycles_[4];
   unsigned int nb_cycles_;
   unsigned int cycle_index_;

   // Registers
   unsigned short bltcon0_;
   unsigned short bltcon1_;
   unsigned short afwm_;
   unsigned short alwm_;
   unsigned short dat_[4];       // BLTxDAT (D = last result)
   unsigned short modulo_[4];
   unsigned int address_[4];

   // Size
   unsigned int width_;
   unsigned int height_;
   unsigned int width_count_;
   unsigned int height_count_;

   // Data path state
   unsigned short a_old_;
   unsigned short b_old_;
   bool fill_carry_;

   // Line mode state
   bool sign_;
   bool sign_del_;
   bool first_pixel_;
   bool first_write_;
};
