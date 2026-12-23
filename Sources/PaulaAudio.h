#pragma once
class StateArchive;
// Paula (8364) audio section : the four DMA / CPU driven channels, up to the DAC current output.
//
// Reference : Amiga Hardware Reference Manual, chapter 5 ("Audio State Diagram").
// Time base : 1 tick = 1 color clock (CCK, 3 546 895 Hz on PAL).
//
// States (sq2, sq1, sq0) :
//   000 IDLE      nothing to do. The DAC keeps the last byte.
//   001 DMA_ON    DMA was enabled : waiting for a first word. This one is thrown away, the fetch is only
//                 there to make Agnus reload its pointer from AUDxLC.
//   101 DMA_WAIT  waiting for the first real word
//   010 HIGH      bits 15-8 of the buffer are converted, for AUDxPER ticks
//   011 LOW       bits  7-0 of the buffer are converted, for AUDxPER ticks
//
// Volume : on the chip it is not a multiplier. A 6 bit counter clocked by CCK chops the DAC output :
// it is on when counter < AUDxVOL (pulse width modulation, 3 546 895 / 64 = 55.4 kHz). The analog
// filters then give the mean value. This is modelled as is.
class PaulaAudio
{
public:
   static const int NB_CHANNELS = 4;

   // Snapshot : gives every member
   void SyncState(StateArchive& archive);
   static const unsigned short INT_AUD0 = 0x0080;     // INTREQ bit of the channel 0 (1 to 3 follow)

   enum State
   {
      IDLE = 0,
      DMA_ON = 1,
      HIGH = 2,
      LOW = 3,
      DMA_WAIT = 5,
   };

   PaulaAudio();
   void Reset();

   ////////////////////////////////
   // Registers
   void SetLocationHigh(int channel, unsigned short data);
   void SetLocationLow(int channel, unsigned short data);
   void SetLength(int channel, unsigned short data) { channels_[channel].len = data; }
   void SetPeriod(int channel, unsigned short data) { channels_[channel].per = data; }
   void SetVolume(int channel, unsigned short data);
   void SetAdkCon(unsigned short adkcon);

   // AUDxDAT, written by the CPU, the Copper, or by the DMA.
   // dma_enabled : bit x = DMA of the channel x is on (DMAEN & AUDxEN). intreq : current INTREQ.
   // Returns the INTREQ bits to set.
   unsigned short WriteData(int channel, unsigned short data, unsigned int dma_enabled, unsigned short intreq);

   ////////////////////////////////
   // One color clock. Returns the INTREQ bits to set.
   unsigned short Tick(unsigned int dma_enabled, unsigned short intreq);

   ////////////////////////////////
   // DMA (Agnus side)
   // Paula sends its requests to Agnus once per line : call this at the start of each line.
   void LatchDmaRequests();
   // Is there a word to fetch in the slot of this channel ? If yes, gives its address (and moves the pointer)
   bool DmaSlot(int channel, unsigned int& address);

   ////////////////////////////////
   // Output of the DACs for this color clock : two channels are wired together on each side.
   // Left = 0 + 3, Right = 1 + 2. Range : -256 .. 254
   int GetLeft() const { return Dac(0) + Dac(3); }
   int GetRight() const { return Dac(1) + Dac(2); }

   // Debug / tests
   State GetState(int channel) const { return channels_[channel].state; }
   int GetSample(int channel) const { return channels_[channel].sample; }
   unsigned int GetVolume(int channel) const { return channels_[channel].vol; }
   unsigned short GetPeriod(int channel) const { return channels_[channel].per; }

private:
   struct Channel
   {
      State state;

      // Registers (back-up latches)
      unsigned int lc;
      unsigned short len;
      unsigned short per;
      unsigned int vol;             // 0 .. 64
      unsigned short dat;           // Holding latch

      // Counters and buffers
      unsigned int pt;              // Agnus DMA pointer
      unsigned short length_count;
      unsigned int period_count;
      unsigned short buffer;        // Word being converted
      int sample;                   // Byte on the DAC input (signed)
      int dac;                      // Same, or 0 when the channel is only used as a modulator

      bool intreq2;                 // End of block : interrupt at the start of the next word
      bool request;                 // AUDxDR
      bool request_reload;          // AUDxDSR : the pointer is reloaded from AUDxLC after this fetch
      bool latched_request;
      bool latched_reload;

      // ADKCON : this channel modulates the next one, and is silent
      bool attach_volume;
      bool attach_period;
   };

   int Dac(int channel) const { return (volume_count_ < channels_[channel].vol) ? channels_[channel].dac : 0; }

   void Request(Channel& channel);
   void LoadPeriod(Channel& channel) { channel.period_count = (channel.per == 0) ? 0x10000 : channel.per; }
   void LoadBuffer(int index, bool to_period);
   void SetSample(Channel& channel, unsigned int byte);

   Channel channels_[NB_CHANNELS];
   unsigned int volume_count_;      // PWM counter (6 bits)
};
