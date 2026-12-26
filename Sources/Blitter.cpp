#include "Blitter.h"
#include "StateArchive.h"

#include "Motherboard.h"

namespace
{
   // DMACON / DMACONR bits
   const unsigned short DMAF_BZERO = 0x2000;
   const unsigned short DMAF_BBUSY = 0x4000;
   // INTREQ
   const unsigned short INTF_BLIT = 0x0040;
   // BLTCON1
   const unsigned short BC1_LINE = 0x0001;
   const unsigned short BC1_SING = 0x0002;    // line mode : one dot per horizontal line
   const unsigned short BC1_FCI = 0x0004;     // area mode : fill carry in
   const unsigned short BC1_IFE = 0x0008;
   const unsigned short BC1_EFE = 0x0010;
   const unsigned short BC1_AUL = 0x0004;     // line mode octant bits
   const unsigned short BC1_SUL = 0x0008;
   const unsigned short BC1_SUD = 0x0010;
}

Blitter::Blitter() : motherboard_(nullptr), dmacon_(nullptr)
{
   Reset();
}

Blitter::~Blitter()
{
}

void Blitter::Reset()
{
   state_ = BLT_IDLE;
   start_pending_ = false;
   nb_cycles_ = cycle_index_ = 0;
   bltcon0_ = bltcon1_ = 0;
   afwm_ = alwm_ = 0xFFFF;
   for (int i = 0; i < 4; i++)
   {
      cycles_[i] = CH_IDLE;
      dat_[i] = 0;
      modulo_[i] = 0;
      address_[i] = 0;
   }
   width_ = height_ = width_count_ = height_count_ = 0;
   a_old_ = b_old_ = 0;
   fill_carry_ = false;
   sign_ = sign_del_ = false;
   first_pixel_ = first_write_ = false;
}

//////////////////////////////////////////////
// Data path

// Barrel shifter. Ascending : the shift goes right, bits come from the previous word.
// Descending : the shift goes left, bits come from the previous (right hand) word.
unsigned short Blitter::Shift(bool desc, unsigned int shift, unsigned short old_data, unsigned short new_data)
{
   shift &= 0xF;
   if (desc)
      return static_cast<unsigned short>((((static_cast<unsigned int>(new_data) << 16) | old_data) >> (16 - shift)) & 0xFFFF);
   return static_cast<unsigned short>((((static_cast<unsigned int>(old_data) << 16) | new_data) >> shift) & 0xFFFF);
}

// LF bit n is the output for the combination n = A<<2 | B<<1 | C
unsigned short Blitter::MinTerm(unsigned char lf, unsigned short a, unsigned short b, unsigned short c)
{
   unsigned short d = 0;
   if (lf & 0x01) d |= ~a & ~b & ~c;
   if (lf & 0x02) d |= ~a & ~b & c;
   if (lf & 0x04) d |= ~a & b & ~c;
   if (lf & 0x08) d |= ~a & b & c;
   if (lf & 0x10) d |= a & ~b & ~c;
   if (lf & 0x20) d |= a & ~b & c;
   if (lf & 0x40) d |= a & b & ~c;
   if (lf & 0x80) d |= a & b & c;
   return d;
}

// Area fill, from bit 0 (right) to bit 15 (left). Each 1 toggles the fill state.
// Inclusive : the lines are kept. Exclusive : only the right edge of a filled zone is kept.
unsigned short Blitter::Fill(bool inclusive, bool& carry, unsigned short data)
{
   unsigned short out = 0;
   for (int i = 0; i < 16; i++)
   {
      const bool bit = (data >> i) & 1;
      if (bit)
         carry = !carry;
      if (carry || (inclusive && bit))
         out |= (1 << i);
   }
   return out;
}

//////////////////////////////////////////////
// Sequencing

void Blitter::Start()
{
   start_pending_ = false;
   a_old_ = b_old_ = 0;
   fill_carry_ = (bltcon1_ & BC1_FCI) != 0;
   dmacon_->dmacon_ |= DMAF_BZERO;
   width_count_ = width_;
   height_count_ = height_;

   if (bltcon1_ & BC1_LINE)
   {
      first_pixel_ = true;
      first_write_ = true;
      state_ = BLT_LINE_1;
   }
   else
   {
      // One word = one cycle per enabled channel. In fill mode the C cycle is always there.
      // A blit cycle takes at least 2 memory cycles.
      nb_cycles_ = 0;
      if (Use(CH_A)) cycles_[nb_cycles_++] = CH_A;
      if (Use(CH_B)) cycles_[nb_cycles_++] = CH_B;
      if (Use(CH_C) || (bltcon1_ & (BC1_IFE | BC1_EFE))) cycles_[nb_cycles_++] = CH_C;
      if (Use(CH_D)) cycles_[nb_cycles_++] = CH_D;
      while (nb_cycles_ < 2) cycles_[nb_cycles_++] = CH_IDLE;
      cycle_index_ = 0;
      state_ = BLT_AREA;
   }
}

void Blitter::Finish()
{
   state_ = BLT_IDLE;
   dmacon_->dmacon_ &= ~DMAF_BBUSY;
   motherboard_->GetPaula()->Int(INTF_BLIT);
}

bool Blitter::DmaTick()
{
   if (state_ == BLT_IDLE)
   {
      if (!start_pending_ || !Running())
         return false;
      Start();
   }
   if (!Running())
      return false;

   if (state_ == BLT_AREA)
      return AreaCycle();
   return LineCycle();
}

void Blitter::SetResult(unsigned short d)
{
   dat_[CH_D] = d;
   if (d != 0)
      dmacon_->dmacon_ &= ~DMAF_BZERO;
}

//////////////////////////////////////////////
// Area mode

bool Blitter::AreaCycle()
{
   const Channel ch = cycles_[cycle_index_];
   bool bus_used = false;

   if (ch == CH_A || ch == CH_B || (ch == CH_C && Use(CH_C)))
   {
      dat_[ch] = motherboard_->GetBus()->Read16(address_[ch]);
      address_[ch] += Descending() ? -2 : 2;
      bus_used = true;
   }

   if (++cycle_index_ == nb_cycles_)
   {
      cycle_index_ = 0;
      bus_used |= ComputeAreaWord();
      NextAreaWord();
   }
   return bus_used;
}

bool Blitter::ComputeAreaWord()
{
   const bool desc = Descending();
   const bool first_word = (width_count_ == width_);
   const bool last_word = (width_count_ == 1);

   unsigned short mask = 0xFFFF;
   if (first_word) mask &= afwm_;
   if (last_word) mask &= alwm_;

   const unsigned short a = dat_[CH_A] & mask;
   const unsigned short a_hold = Shift(desc, bltcon0_ >> 12, a_old_, a);
   a_old_ = a;
   const unsigned short b_hold = Shift(desc, bltcon1_ >> 12, b_old_, dat_[CH_B]);
   b_old_ = dat_[CH_B];

   unsigned short d = MinTerm(bltcon0_ & 0xFF, a_hold, b_hold, dat_[CH_C]);
   if (bltcon1_ & (BC1_IFE | BC1_EFE))
   {
      if (first_word)
         fill_carry_ = (bltcon1_ & BC1_FCI) != 0;
      d = Fill((bltcon1_ & BC1_IFE) != 0, fill_carry_, d);
   }
   SetResult(d);

   if (Use(CH_D))
   {
      motherboard_->GetBus()->Write16(address_[CH_D], d);
      address_[CH_D] += desc ? -2 : 2;
      return true;
   }
   return false;
}

void Blitter::NextAreaWord()
{
   if (--width_count_ != 0)
      return;

   // End of line : modulos
   for (int ch = CH_A; ch <= CH_D; ch++)
   {
      if (Use(static_cast<Channel>(ch)))
      {
         const int mod = static_cast<short>(modulo_[ch]);
         address_[ch] += Descending() ? -mod : mod;
      }
   }
   width_count_ = width_;
   if (--height_count_ == 0)
      Finish();
}

//////////////////////////////////////////////
// Line mode (Minimig BLT_L1..BLT_L4, 4 cycles per pixel)

bool Blitter::LineCycle()
{
   switch (state_)
   {
   case BLT_LINE_1:
   {
      // Error accumulator (BLTAPT) : + BLTBMOD (4dy) if negative, + BLTAMOD (4dy-4dx) otherwise.
      // sign_del_ keeps the sign used for this pixel's steps.
      const int mod = static_cast<short>(sign_ ? modulo_[CH_B] : modulo_[CH_A]);
      address_[CH_A] += mod;
      sign_del_ = sign_;
      sign_ = (address_[CH_A] & 0x8000) != 0;
      state_ = BLT_LINE_2;
      return false;
   }
   case BLT_LINE_2:
      state_ = BLT_LINE_3;
      if (Use(CH_C))
      {
         dat_[CH_C] = motherboard_->GetBus()->Read16(address_[CH_C]);
         return true;
      }
      return false;
   case BLT_LINE_3:
      state_ = BLT_LINE_4;
      return false;
   case BLT_LINE_4:
   {
      const unsigned int ash = (bltcon0_ >> 12) & 0xF;
      const unsigned int bsh = (bltcon1_ >> 12) & 0xF;
      const bool sud = (bltcon1_ & BC1_SUD) != 0;
      const bool sul = (bltcon1_ & BC1_SUL) != 0;
      const bool aul = (bltcon1_ & BC1_AUL) != 0;

      // Pixel : A data shifted to ASH, texture = bit BSH of B data
      const unsigned short a_hold = Shift(false, ash, 0, dat_[CH_A] & afwm_);
      const unsigned short b_hold = ((dat_[CH_B] >> bsh) & 1) ? 0xFFFF : 0;
      const unsigned short d = MinTerm(bltcon0_ & 0xFF, a_hold, b_hold, dat_[CH_C]);
      SetResult(d);

      // Write : first pixel at BLTDPT, then at the C pointer. ONEDOT : one pixel per line.
      bool bus_used = false;
      const bool write = Use(CH_D) && (!(bltcon1_ & BC1_SING) || !sud || first_pixel_);
      if (write)
      {
         motherboard_->GetBus()->Write16(first_write_ ? address_[CH_D] : address_[CH_C], d);
         bus_used = true;
      }
      first_write_ = false;
      first_pixel_ = !sign_del_;

      // Steps. SUD=1 : X is the major axis (always steps), Y steps when the sign was positive.
      const bool inc_x = (sud && !aul) || (!sud && !sul && !sign_del_);
      const bool dec_x = (sud && aul) || (!sud && sul && !sign_del_);
      const bool inc_y = (!sud && !aul) || (sud && !sul && !sign_del_);
      const bool dec_y = (!sud && aul) || (sud && sul && !sign_del_);

      if (inc_x && ash == 0xF) address_[CH_C] += 2;
      if (dec_x && ash == 0x0) address_[CH_C] -= 2;
      const int mod_c = static_cast<short>(modulo_[CH_C]);
      if (inc_y) address_[CH_C] += mod_c;
      if (dec_y) address_[CH_C] -= mod_c;

      unsigned int new_ash = ash;
      if (inc_x) new_ash = (ash + 1) & 0xF;
      if (dec_x) new_ash = (ash - 1) & 0xF;
      bltcon0_ = static_cast<unsigned short>((bltcon0_ & 0x0FFF) | (new_ash << 12));
      bltcon1_ = static_cast<unsigned short>((bltcon1_ & 0x0FFF) | (((bsh - 1) & 0xF) << 12));

      if (--height_count_ == 0)
         Finish();
      else
         state_ = BLT_LINE_1;
      return bus_used;
   }
   default:
      return false;
   }
}

//////////////////////////////////////////////
// Blitter Register access
void Blitter::SetDmaCon(DMAControl* dmacon)
{
   dmacon_ = dmacon;
}

void Blitter::SetBltSize(unsigned short data)
{
   height_ = data >> 6;
   if (height_ == 0)
      height_ = 1024;
   width_ = data & 0x3F;
   if (width_ == 0)
      width_ = 0x40;

   // Starts as soon as blitter DMA is enabled. Busy is set at once (Fat Agnus behaviour).
   state_ = BLT_IDLE;
   start_pending_ = true;
   dmacon_->dmacon_ |= DMAF_BBUSY;
}

void Blitter::SetBltDat(unsigned char zone, unsigned short data)
{
   if (zone < 4)
      dat_[zone] = data;
}

// zone : channel (0=A .. 3=D), +0x20 for the high word
void Blitter::SetBltPt(unsigned char zone, unsigned short data)
{
   const unsigned int ch = zone & 0x3;
   if (zone & 0x20)
      address_[ch] = (address_[ch] & 0xFFFF) | ((data & 0x7) << 16);
   else
      address_[ch] = (address_[ch] & 0xFFFF0000) | (data & 0xFFFE);
}

void Blitter::SetBltMod(unsigned char zone, unsigned short data)
{
   if (zone < 4)
      modulo_[zone] = data;
}

void Blitter::SetBltMaskA(bool low, unsigned short data)
{
   // BLTAFWM ($044) / BLTALWM ($046)
   if (low)
      afwm_ = data;
   else
      alwm_ = data;
}

/////////////////////////////////////////////////////////////////////////////
// Snapshot
void Blitter::SyncState(StateArchive& archive)
{
   archive.Tag(0x424C5430);      // BLT0
   archive.Sync(state_, start_pending_, cycles_, nb_cycles_, cycle_index_, bltcon0_, bltcon1_, afwm_, alwm_, dat_, modulo_, address_,
      width_, height_, width_count_, height_count_, a_old_, b_old_, fill_carry_, sign_, sign_del_, first_pixel_, first_write_);
}
