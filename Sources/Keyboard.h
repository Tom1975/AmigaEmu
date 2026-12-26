#pragma once
class StateArchive;
#include <deque>
#include <mutex>

#include "CIA8520.h"

// A500 keyboard (6570 controller), connected to the serial port of CIA-A : KDAT on SP, KCLK on CNT.
//
// Protocol (Hardware Reference Manual, "Keyboard") :
// - a byte is the key code (bits 6-0) and the "released" flag (bit 7), rotated left by one :
//   it is sent 6-5-4-3-2-1-0-7, active low, about 60 us per bit. The CIA shifts it in on the rising
//   edge of KCLK and raises its SP interrupt after 8 bits.
// - the computer acknowledges by pulling KDAT low (CIA serial port in output mode) for at least 85 us.
// - without handshake after 143 ms, the keyboard is out of sync : it clocks out a 1 bit every 143 ms
//   until the handshake comes, then sends "lost sync" ($F9) and the lost code again.
// - at power-up : synchronisation as above, then "initiate power-up key stream" ($FD), the keys held
//   down, and "terminate key stream" ($FE).
class Keyboard
{
public:
   // Special codes
   static constexpr unsigned char LOST_SYNC = 0xF9;
   static constexpr unsigned char BUFFER_OVERFLOW = 0xFA;
   static constexpr unsigned char SELF_TEST_FAILED = 0xFC;
   static constexpr unsigned char POWER_UP_START = 0xFD;
   static constexpr unsigned char POWER_UP_END = 0xFE;

   // Timings, in E clocks (709 379 Hz)
   static constexpr unsigned int BIT_TICKS = 43;          // ~60 us per bit
   static constexpr unsigned int TIMEOUT_TICKS = 101442;  // 143 ms
   static constexpr unsigned int GAP_TICKS = 140;         // ~200 us between the handshake and the next byte
   static constexpr unsigned int POWER_UP_TICKS = 70938;  // ~100 ms of self test

   Keyboard();
   virtual ~Keyboard();

   // Snapshot : gives every member
   void SyncState(StateArchive& archive);

   void SetCIA(CIA8520* cia) { cia_ = cia; }

   // Power-up : self test, synchronisation, then $FD / $FE
   void Reset();

   // Key pressed or released on the host, any thread. code : Amiga raw key code (0x00 - 0x67)
   void KeyEvent(unsigned char code, bool pressed);

   // One E clock (emulation thread)
   void Tick();

   // KDAT driven by the computer : true when the CIA serial port is in output mode (line low)
   void SetDataLineLow(bool low);

   // Bytes waiting to be sent (for the tests)
   size_t GetQueueSize();
   bool IsSynchronised() const { return state_ != SYNC; }

private:
   enum State
   {
      SELF_TEST,     // after power-up
      IDLE,          // nothing to send
      SENDING,       // shifting a byte out
      WAIT_ACK,      // byte sent, waiting for the handshake
      SYNC,          // out of sync : one bit every 143 ms until the handshake
      GAP,           // handshake received, short pause before the next byte
   };

   void StartByte(unsigned char raw);
   void SendBit(unsigned int t, bool one);

   CIA8520* cia_;
   State state_;
   unsigned int counter_;     // E clocks in the current state

   // Byte in progress (raw : code | released << 7)
   unsigned char current_raw_;
   unsigned char shift_;      // bits still to send, in the order of the line
   int bits_left_;
   bool power_up_;            // synchronisation of the power-up : no $F9, the key stream follows

   // Handshake : KDAT pulled low by the computer, then released
   bool data_line_low_;
   bool handshake_;

   // Keys from the host
   std::mutex queue_mutex_;
   std::deque<unsigned char> queue_;
   static constexpr size_t QUEUE_SIZE = 10;   // buffer of the keyboard controller
   bool overflow_;
};
