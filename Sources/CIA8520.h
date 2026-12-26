#pragma once
class StateArchive;
#include <cstddef>

class Motherboard;
class Keyboard;

class CIA8520
{
public:
   CIA8520(Motherboard* motherboard, Keyboard * keyboard, unsigned short intreq);
   virtual ~CIA8520();

   // Snapshot : gives every member
   void SyncState(StateArchive& archive);

   void Reset();

   // Phi-2
   void Tick();
   void Tod();

   // Access via bus
   unsigned char In(unsigned char addr);
   void Out (unsigned char addr, unsigned char data);

   // External access
   // Level of the pins : an input pin (DDR = 0) is pulled up
   unsigned char GetPA() { return static_cast<unsigned char>(pra_ | ~ddra_); };
   unsigned char GetPB() { return static_cast<unsigned char>(prb_ | ~ddrb_); };

   // sp, cnt, 
   void Sp(bool set);
   void Cnt(bool set);

   // todo
   // tod, pc, flag, irq...
   void Flag(bool set);

protected:
   // Inner values
   unsigned char pra_;
   unsigned char ddra_;
   unsigned char prb_;
   unsigned char ddrb_;

   unsigned short timer_a_;
   unsigned short timer_a_latch_;
   unsigned short timer_b_;
   unsigned short timer_b_latch_;

   // event .
   bool tod_counter_on_;
   unsigned int event_;
   unsigned int alarm_;
   unsigned int latched_alarm_ = 0;

   // Serial handling
   unsigned char sdr_;
   unsigned char shift_register_;   // input : SDR is loaded from it after 8 bits
   size_t sdr_shift_size_;
   bool sp_;
   bool cnt_;
   // Output mode : half bits still to shift out (2 timer A underflows per bit), and SDR written meanwhile
   unsigned int sdr_out_half_bits_;
   bool sdr_out_pending_;
   bool flag_;
   Keyboard* keyboard_;

   // Interruption
   unsigned char icr_;
   unsigned char icr_mask_;

   // INT number
   unsigned short intreq_;

   void HandleControlRegister(unsigned int timer);
   void SetInterrupt(unsigned char source);
   bool CountDown(unsigned short& timer, unsigned short latch, unsigned char& control, unsigned char source);
   unsigned char cra_;
   unsigned char crb_;

   // Connexions
   Motherboard* motherboard_;
};