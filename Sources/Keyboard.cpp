#include "Keyboard.h"
#include "StateArchive.h"

Keyboard::Keyboard() :
   cia_(nullptr), state_(SELF_TEST), counter_(0), current_raw_(0), shift_(0), bits_left_(0),
   power_up_(true), data_line_low_(false), handshake_(false), overflow_(false)
{
}

Keyboard::~Keyboard()
{
}

void Keyboard::Reset()
{
   state_ = SELF_TEST;
   counter_ = 0;
   bits_left_ = 0;
   power_up_ = true;
   handshake_ = false;
   data_line_low_ = false;
   {
      std::lock_guard<std::mutex> lock(queue_mutex_);
      queue_.clear();
      overflow_ = false;
   }
   if (cia_ != nullptr)
   {
      cia_->Sp(true);
      cia_->Cnt(true);
   }
}

void Keyboard::KeyEvent(unsigned char code, bool pressed)
{
   std::lock_guard<std::mutex> lock(queue_mutex_);
   if (queue_.size() >= QUEUE_SIZE)
   {
      overflow_ = true;
      return;
   }
   queue_.push_back(static_cast<unsigned char>((code & 0x7F) | (pressed ? 0 : 0x80)));
}

size_t Keyboard::GetQueueSize()
{
   std::lock_guard<std::mutex> lock(queue_mutex_);
   return queue_.size();
}

void Keyboard::SetDataLineLow(bool low)
{
   // The handshake is the low pulse : it is complete when the line is released
   if (data_line_low_ && !low)
      handshake_ = true;
   data_line_low_ = low;
}

void Keyboard::StartByte(unsigned char raw)
{
   current_raw_ = raw;
   // Rotated left : bits 6-0 then bit 7
   shift_ = static_cast<unsigned char>((raw << 1) | (raw >> 7));
   bits_left_ = 8;
   counter_ = 0;
   state_ = SENDING;
}

// One bit : data, then a KCLK pulse. Active low : a 1 is a low line
void Keyboard::SendBit(unsigned int t, bool one)
{
   const unsigned int phase = t % BIT_TICKS;
   if (phase == 0)
      cia_->Sp(!one);
   else if (phase == BIT_TICKS / 3)
      cia_->Cnt(false);
   else if (phase == 2 * BIT_TICKS / 3)
      cia_->Cnt(true);
}

void Keyboard::Tick()
{
   if (cia_ == nullptr)
      return;
   // E clocks spent in the current state before this one
   const unsigned int t = counter_++;

   switch (state_)
   {
   case SELF_TEST:
      if (counter_ >= POWER_UP_TICKS)
      {
         // Synchronisation first
         state_ = SYNC;
         counter_ = 0;
         handshake_ = false;
      }
      break;

   case IDLE:
   {
      // Do not talk while the computer holds the line
      if (data_line_low_)
         break;
      std::lock_guard<std::mutex> lock(queue_mutex_);
      if (overflow_)
      {
         overflow_ = false;
         StartByte(BUFFER_OVERFLOW);
      }
      else if (!queue_.empty())
      {
         StartByte(queue_.front());
         queue_.pop_front();
      }
      break;
   }

   case SENDING:
      SendBit(t, (shift_ & 0x80) != 0);
      if (t % BIT_TICKS == BIT_TICKS - 1)
      {
         shift_ <<= 1;
         if (--bits_left_ == 0)
         {
            cia_->Sp(true);   // Line released
            state_ = WAIT_ACK;
            counter_ = 0;
            handshake_ = false;
         }
      }
      break;

   case WAIT_ACK:
      if (handshake_)
      {
         handshake_ = false;
         state_ = GAP;
         counter_ = 0;
      }
      else if (counter_ >= TIMEOUT_TICKS)
      {
         // Lost : synchronise again, then send $F9 and this byte again
         std::lock_guard<std::mutex> lock(queue_mutex_);
         queue_.push_front(current_raw_);
         queue_.push_front(LOST_SYNC);
         state_ = SYNC;
         counter_ = 0;
      }
      break;

   case SYNC:
      // A 1 bit, then 143 ms to wait for the handshake
      if (t < BIT_TICKS)
         SendBit(t, true);
      else if (t == BIT_TICKS)
         cia_->Sp(true);
      if (handshake_)
      {
         handshake_ = false;
         state_ = GAP;
         counter_ = 0;
         if (power_up_)
         {
            power_up_ = false;
            std::lock_guard<std::mutex> lock(queue_mutex_);
            queue_.push_front(POWER_UP_END);
            queue_.push_front(POWER_UP_START);
         }
      }
      else if (counter_ >= TIMEOUT_TICKS)
      {
         counter_ = 0;
      }
      break;

   case GAP:
      if (!data_line_low_ && counter_ >= GAP_TICKS)
      {
         state_ = IDLE;
         counter_ = 0;
      }
      break;
   }
}

/////////////////////////////////////////////////////////////////////////////
// Snapshot
void Keyboard::SyncState(StateArchive& archive)
{
   std::lock_guard<std::mutex> lock(queue_mutex_);
   archive.Tag(0x4B455930);      // KEY0
   archive.Sync(state_, counter_, current_raw_, shift_, bits_left_, power_up_, data_line_low_, handshake_, overflow_);
   size_t count = queue_.size();
   archive.Sync(count);
   if (!archive.IsOk() || count > 256)
   {
      archive.Fail();
      return;
   }
   queue_.resize(count);
   for (unsigned char& code : queue_)
      archive.Sync(code);
}
