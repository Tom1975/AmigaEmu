#include "PaulaAudio.h"
#include "StateArchive.h"

PaulaAudio::PaulaAudio()
{
   Reset();
}

void PaulaAudio::Reset()
{
   for (auto& channel : channels_)
      channel = Channel();
   volume_count_ = 0;
}

////////////////////////////////
// Registers
void PaulaAudio::SetLocationHigh(int channel, unsigned short data)
{
   // 512 KB of chip RAM : 3 significant bits
   channels_[channel].lc = (channels_[channel].lc & 0xFFFF) | ((data & 0x7) << 16);
}

void PaulaAudio::SetLocationLow(int channel, unsigned short data)
{
   channels_[channel].lc = (channels_[channel].lc & 0xFFFF0000) | (data & 0xFFFE);
}

void PaulaAudio::SetVolume(int channel, unsigned short data)
{
   // Bit 6 forces the maximum, whatever the others
   channels_[channel].vol = (data & 0x40) ? 64 : (data & 0x3F);
}

void PaulaAudio::SetAdkCon(unsigned short adkcon)
{
   for (int i = 0; i < NB_CHANNELS; i++)
   {
      channels_[i].attach_volume = (adkcon & (0x01 << i)) != 0;
      channels_[i].attach_period = (adkcon & (0x10 << i)) != 0;
      SetSample(channels_[i], channels_[i].sample);
   }
}

////////////////////////////////
// State machine
void PaulaAudio::Request(Channel& channel)
{
   // The request for the last word of the block also asks for the pointer to be reloaded
   channel.request = true;
   if (channel.length_count == 1)
      channel.request_reload = true;
}

void PaulaAudio::SetSample(Channel& channel, unsigned int byte)
{
   channel.sample = static_cast<signed char>(byte & 0xFF);
   channel.dac = (channel.attach_volume || channel.attach_period) ? 0 : channel.sample;
}

// Holding latch => buffer, or => register of the next channel in attached mode.
// With both modulations, words are used for the volume and the period in turn.
void PaulaAudio::LoadBuffer(int index, bool to_period)
{
   Channel& channel = channels_[index];
   if (!to_period)
      channel.buffer = channel.dat;

   // The channel 3 has nothing to modulate
   if (index + 1 >= NB_CHANNELS)
      return;
   if (to_period)
      SetPeriod(index + 1, channel.dat);
   else if (channel.attach_volume)
      SetVolume(index + 1, channel.dat);
}

unsigned short PaulaAudio::WriteData(int index, unsigned short data, unsigned int dma_enabled, unsigned short intreq)
{
   Channel& channel = channels_[index];
   const bool dma_on = (dma_enabled >> index) & 1;
   const unsigned short int_bit = INT_AUD0 << index;
   unsigned short interrupt = 0;

   channel.dat = data;

   switch (channel.state)
   {
   case IDLE:
      // CPU driven channel : starts if the previous interrupt was acknowledged
      if (!dma_on && (intreq & int_bit) == 0)
      {
         interrupt = int_bit;
         LoadBuffer(index, false);
         LoadPeriod(channel);
         channel.period_count++;       // This color clock is not counted (Tick comes after)
         SetSample(channel, channel.buffer >> 8);
         channel.state = HIGH;
      }
      break;

   case DMA_ON:
      // Location and length are latched : the CPU can write the ones of the next block
      interrupt = int_bit;
      Request(channel);
      if (channel.length_count != 1)
         channel.length_count--;
      channel.state = DMA_WAIT;
      break;

   case DMA_WAIT:
      LoadBuffer(index, false);
      LoadPeriod(channel);
         channel.period_count++;       // This color clock is not counted (Tick comes after)
      SetSample(channel, channel.buffer >> 8);
      channel.intreq2 = false;
      if (!channel.attach_period || channel.attach_volume)
         Request(channel);
      channel.state = HIGH;
      break;

   case HIGH:
   case LOW:
      if (dma_on)
      {
         if (channel.length_count == 1)
         {
            // Last word of the block
            channel.length_count = channel.len;
            channel.intreq2 = true;
         }
         else
         {
            channel.length_count--;       // 0 is 65536 words
         }
      }
      break;
   }
   return interrupt;
}

unsigned short PaulaAudio::Tick(unsigned int dma_enabled, unsigned short intreq)
{
   unsigned short interrupt = 0;
   volume_count_ = (volume_count_ + 1) & 0x3F;

   for (int i = 0; i < NB_CHANNELS; i++)
   {
      Channel& channel = channels_[i];
      const bool dma_on = (dma_enabled >> i) & 1;

      switch (channel.state)
      {
      case IDLE:
         if (dma_on)
         {
            channel.length_count = channel.len;
            channel.intreq2 = false;
            channel.request = true;
            channel.request_reload = true;
            channel.state = DMA_ON;
         }
         break;

      case DMA_ON:
      case DMA_WAIT:
         if (!dma_on)
         {
            channel.request = channel.request_reload = false;
            channel.state = IDLE;
         }
         break;

      case HIGH:
         if (--channel.period_count == 0)
         {
            if (channel.attach_period)
            {
               // One more word is used here, for the period of the next channel
               LoadBuffer(i, true);
               if (dma_on)
               {
                  Request(channel);
                  if (channel.intreq2)
                     interrupt |= INT_AUD0 << i;
                  channel.intreq2 = false;
               }
               else
               {
                  interrupt |= INT_AUD0 << i;
               }
            }
            LoadPeriod(channel);
            SetSample(channel, channel.buffer);
            channel.state = LOW;
         }
         break;

      case LOW:
         if (--channel.period_count == 0)
         {
            const unsigned short int_bit = INT_AUD0 << i;
            if (!dma_on && (intreq & int_bit) != 0)
            {
               // No DMA, and the CPU did not answer to the last interrupt : end of the sound
               channel.request = channel.request_reload = false;
               channel.intreq2 = false;
               channel.state = IDLE;
               break;
            }

            // Without a new word, the same one is played again
            LoadBuffer(i, false);
            LoadPeriod(channel);
            SetSample(channel, channel.buffer >> 8);
            if (!channel.attach_period || channel.attach_volume)
            {
               if (dma_on)
               {
                  Request(channel);
                  if (channel.intreq2)
                     interrupt |= int_bit;
                  channel.intreq2 = false;
               }
               else
               {
                  interrupt |= int_bit;
               }
            }
            channel.state = HIGH;
         }
         break;
      }
   }
   return interrupt;
}

////////////////////////////////
// DMA
void PaulaAudio::LatchDmaRequests()
{
   for (auto& channel : channels_)
   {
      channel.latched_request = channel.request;
      channel.latched_reload = channel.request_reload;
      channel.request = channel.request_reload = false;
   }
}

bool PaulaAudio::DmaSlot(int index, unsigned int& address)
{
   Channel& channel = channels_[index];
   if (!channel.latched_request)
      return false;

   channel.latched_request = false;
   address = channel.pt;
   channel.pt = channel.latched_reload ? channel.lc : ((channel.pt + 2) & 0x7FFFF);
   return true;
}

/////////////////////////////////////////////////////////////////////////////
// Snapshot
void PaulaAudio::SyncState(StateArchive& archive)
{
   archive.Tag(0x41554430);      // AUD0
   for (Channel& c : channels_)
      archive.Sync(c.state, c.lc, c.len, c.per, c.vol, c.dat, c.pt, c.length_count, c.period_count, c.buffer, c.sample, c.dac, c.intreq2,
         c.request, c.request_reload, c.latched_request, c.latched_reload, c.attach_volume, c.attach_period);
   archive.Sync(volume_count_);
}
