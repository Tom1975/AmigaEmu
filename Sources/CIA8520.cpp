#include "CIA8520.h"
#include "StateArchive.h"
#include "Motherboard.h"
#include "Keyboard.h"

#define TODIN     0x80
#define SPMODE    0x40
#define INMODE    0x20
#define INMODE_B  0x60
#define LOAD      0x10
#define RUNMODE   0x8
#define OUTMODE   0x4
#define PBON      0x2
#define START     0x1

// ICR values
#define  TA       0x1
#define  TB       0x2
#define  ALARM    0x4
#define  SP       0x8
#define  FLAG     0x10
#define  IR       0x80

CIA8520::CIA8520(Motherboard* motherboard, Keyboard * keyboard, unsigned short intreq) : motherboard_(motherboard), alarm_(0), tod_counter_on_(false), pra_(0xFF), prb_(0xFF), intreq_(intreq), keyboard_(keyboard)
{

   Reset();
}

CIA8520::~CIA8520()
{

}

void CIA8520::Reset()
{
   pra_ = prb_ = ddra_ = ddrb_ = 0;
   timer_a_ = timer_b_ = 0xFFFF;
   event_ = 0;
   sdr_ = icr_ = cra_ = crb_ = 0;
   icr_mask_ = 0;
   timer_b_latch_ = timer_a_latch_ = 0xFFFF;
   sdr_shift_size_ = 0;
   shift_register_ = 0;
   sp_ = true;
   cnt_ = true;
   sdr_out_half_bits_ = 0;
   sdr_out_pending_ = false;
   flag_ = false;
}

void CIA8520::Tod()
{
   if (tod_counter_on_)
   {
      event_ = (event_ + 1) & 0xFFFFFF;
      if (event_ == alarm_)
      {
         icr_ |= ALARM;
         if (icr_mask_ & ALARM)
         {
            icr_ |= IR;
            motherboard_->GetPaula()->Int(intreq_);
         }
      }
   }
}

void CIA8520::SetInterrupt(unsigned char source)
{
   icr_ |= source;
   if (icr_mask_ & source)
   {
      icr_ |= IR;
      motherboard_->GetPaula()->Int(intreq_);
   }
}

// One count. On underflow, the timer is reloaded from its latch : the period is (latch + 1).
// Returns true on underflow
bool CIA8520::CountDown(unsigned short& timer, unsigned short latch, unsigned char& control, unsigned char source)
{
   if (timer != 0)
   {
      timer--;
      return false;
   }
   timer = latch;
   if (control & RUNMODE)
      control &= ~START;
   SetInterrupt(source);
   return true;
}

// E clock (709 kHz)
void CIA8520::Tick()
{
   bool timer_a_underflow = false;
   if ((cra_ & START) && (cra_ & INMODE) == 0)
      timer_a_underflow = CountDown(timer_a_, timer_a_latch_, cra_, TA);

   // Serial port in output mode : one bit every two timer A underflows
   if (timer_a_underflow && (cra_ & SPMODE) && sdr_out_half_bits_ > 0)
   {
      if (--sdr_out_half_bits_ == 0)
      {
         SetInterrupt(SP);
         if (sdr_out_pending_)
         {
            sdr_out_pending_ = false;
            sdr_out_half_bits_ = 16;
         }
      }
   }

   if (crb_ & START)
   {
      // Timer B counts : E clock (00), CNT (01, not connected), timer A underflows (10, or 11 when CNT is high)
      const unsigned char mode = crb_ & INMODE_B;
      if (mode == 0 || ((mode & 0x40) && timer_a_underflow))
         CountDown(timer_b_, timer_b_latch_, crb_, TB);
   }
}

unsigned char CIA8520::In(unsigned char addr)
{
   switch (addr)
   {
   case 0:
      return motherboard_->GetCiaPort(this, true);
   case 1:
      return motherboard_->GetCiaPort(this, false);
   case 2:
      return ddra_;
   case 3:
      return ddrb_;
   case 4:
      return timer_a_ & 0xFF;
   case 5:
      return (timer_a_ >>8) & 0xFF;
   case 6:
      return timer_b_ & 0xFF;
   case 7:
      return (timer_b_ >>8) & 0xFF;
   case 8:
      return event_/*latched_alarm_ */& 0xFF;
   case 9:
      return (event_/*latched_alarm_ */ >>8) & 0xFF;
   case 0xA:
      latched_alarm_ = event_;
      return (latched_alarm_ >>16) & 0xFF;
   case 0xB:
      // Not connected
      break;
   case 0xC:
      return sdr_;
   case 0xD:
   {
      unsigned char tmp_icr = icr_;
      icr_ = 0;
      // Ack INT
      // todo
      return tmp_icr;
      break;
   }
   // CRA
   case 0xE:
      return cra_;
      break;
   // CRB
   case 0xF:
      return crb_;
      break;


   default:
   {
      int dbg = 1;
      break;
   }
   }
   return 0;
}

void CIA8520::Out(unsigned char addr, unsigned char data)
{
   switch (addr)
   {
   case 0:
      // 
      pra_ = data;
      motherboard_->WriteCiaPort(this, true, GetPA(), ddra_);
      break;
   case 1:
      prb_ = data;
      motherboard_->WriteCiaPort(this, false, GetPB(), ddrb_);
      break;
   case 2:
      ddra_ = data;
      motherboard_->WriteCiaPort(this, true, GetPA(), ddra_);
      break;
   case 3:
      ddrb_ = data;
      motherboard_->WriteCiaPort(this, false, GetPB(), ddrb_);
      break;
   case 4:
      timer_a_latch_ &= ~0xFF;
      timer_a_latch_ |= data;
      break;
   case 5:
      timer_a_latch_ &= ~0xFF00;
      timer_a_latch_ |= (data<<8);
      // if stopped : reload the timer
      if ((cra_&START) == 0)
      {
         timer_a_ = timer_a_latch_;
      }
      // One-shot mode : this write also starts the timer
      if (cra_ & RUNMODE)
      {
         timer_a_ = timer_a_latch_;
         cra_ |= START;
      }
      break;
   case 6:
      timer_b_latch_ &= ~0xFF;
      timer_b_latch_ |= data;
      // if stopped : reload the timer
      break;
   case 7:
      timer_b_latch_ &= ~0xFF00;
      timer_b_latch_ |= (data << 8);
      if ((crb_&START) == 0)
      {
         timer_b_ = timer_b_latch_;
      }
      // One-shot mode : this write also starts the timer
      if (crb_ & RUNMODE)
      {
         timer_b_ = timer_b_latch_;
         crb_ |= START;
      }
      break;
   case 8:
      if (crb_ & TODIN)
      {
         alarm_ &= ~0xFF;
         alarm_ |= data;
      }
      else
      {
         event_ &= ~0xFF;
         event_ |= data;
         tod_counter_on_ = true;
      }
      break;
   case 9:
      if (crb_ & TODIN)
      {
         alarm_ &= ~0xFF00;
         alarm_ |= (data << 8);
      }
      else
      {
         event_ &= ~0xFF00;
         event_ |= (data << 8);
         tod_counter_on_ = false;
      }
      break;
   case 0xA:
      if (crb_ & TODIN)
      {
         alarm_ &= ~0xFF0000;
         alarm_ |= (data << 16);
      }
      else
      {
         event_ &= ~0xFF0000;
         event_ |= (data << 16);
         tod_counter_on_ = false;
      }
      break;
   case 0xC:
      sdr_ = data;
      // Output mode : shifted out on timer A underflows
      if (cra_ & SPMODE)
      {
         if (sdr_out_half_bits_ == 0)
            sdr_out_half_bits_ = 16;
         else
            sdr_out_pending_ = true;
      }
      break;
   case 0xD:
   {
      //icr_mask_ = data;
      if (data & 0x80)
         icr_mask_ |= (data & 0x7F);
      else
         icr_mask_ &= ((~data) & 0x7F);

      // Check if INT is to be done
      if (icr_mask_ & icr_)
      {
         if (!(icr_ & IR)) 
         {
            icr_|= 0x80;
            motherboard_->GetPaula()->Int(intreq_);
         }
      }
   }
      
      break;
   case 0xE:
   {
      const unsigned char old_mode = cra_ & SPMODE;
      cra_ = data;
      HandleControlRegister(0);
      if ((cra_ & SPMODE) != old_mode)
      {
         // Serial direction changed : the shift register starts again
         sdr_shift_size_ = 0;
         sdr_out_half_bits_ = 0;
         sdr_out_pending_ = false;
         // Output mode drives the KDAT line low : this is the keyboard handshake
         if (keyboard_ != nullptr)
            keyboard_->SetDataLineLow((cra_ & SPMODE) != 0);
      }
      break;
   }
   case 0xF:
      crb_ = data;
      HandleControlRegister(1);
      break;

   }
}

void CIA8520::HandleControlRegister(unsigned int timer)
{
   unsigned char *ctrl = (timer == 0) ? &cra_ : &crb_;
   
   if (*ctrl & LOAD)
   {
      if (timer == 0)
      {
         timer_a_ = timer_a_latch_;
      }
      else
      {
         timer_b_ = timer_b_latch_;
      }
      *ctrl &= ~LOAD;
   }
}

void CIA8520::Sp(bool set)
{
   sp_ = set;
}

// FLG pin (disk index on CIA-B). The falling edge is latched in ICR until ICR is read, releasing the pin has no effect.
void CIA8520::Flag(bool set)
{
   if (set && !flag_)
      SetInterrupt(FLAG);
   flag_ = set;
}

// CNT pin : in input mode, SP is shifted in on the rising edge. SDR is loaded and the SP interrupt
// raised after 8 bits
void CIA8520::Cnt(bool set)
{
   const bool rising = set && !cnt_;
   cnt_ = set;
   if (!rising || (cra_ & SPMODE))
      return;
   shift_register_ = static_cast<unsigned char>((shift_register_ << 1) | (sp_ ? 1 : 0));
   if (++sdr_shift_size_ == 8)
   {
      sdr_shift_size_ = 0;
      sdr_ = shift_register_;
      SetInterrupt(SP);
   }
}

/////////////////////////////////////////////////////////////////////////////
// Snapshot
void CIA8520::SyncState(StateArchive& archive)
{
   archive.Tag(0x43494130);      // CIA0
   archive.Sync(pra_, ddra_, prb_, ddrb_, timer_a_, timer_a_latch_, timer_b_, timer_b_latch_, tod_counter_on_, event_, alarm_, latched_alarm_,
      sdr_, shift_register_, sdr_shift_size_, sp_, cnt_, sdr_out_half_bits_, sdr_out_pending_, flag_, icr_, icr_mask_, cra_, crb_);
}
