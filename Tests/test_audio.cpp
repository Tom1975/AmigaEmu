// Paula audio channels : state machine, DMA, interrupts, volume, attached modes.
// Expected values come from the Hardware Reference Manual, chapter 5.

#include <cstring>
#include <vector>

#include "gtest/gtest.h"
#include "TestEngineCpu.h"
#include "PaulaAudio.h"

namespace
{
   const unsigned short AUD0 = 0x0080;
   const unsigned int CCK_PER_LINE = 227;

   // PaulaAudio alone, with an ideal Agnus : a line of 227 color clocks, and words from a small memory
   class PaulaRig
   {
   public:
      PaulaAudio audio;
      unsigned int dma = 0;
      unsigned short intreq = 0;
      bool auto_ack = true;            // Interrupts are acknowledged at once
      int nb_int[4] = {};
      std::vector<unsigned int> fetches[4];
      std::vector<unsigned short> memory;
      unsigned int hpos = 0;

      PaulaRig() : memory(0x10000, 0) {}

      void Raise(unsigned short bits)
      {
         for (int i = 0; i < 4; i++)
            if (bits & (AUD0 << i))
               nb_int[i]++;
         if (!auto_ack)
            intreq |= bits;
      }

      void Setup(int channel, unsigned int location, unsigned short length, unsigned short period, unsigned short volume = 64)
      {
         audio.SetLocationHigh(channel, location >> 16);
         audio.SetLocationLow(channel, location & 0xFFFF);
         audio.SetLength(channel, length);
         audio.SetPeriod(channel, period);
         audio.SetVolume(channel, volume);
      }

      void Tick()
      {
         if (hpos == 0)
            audio.LatchDmaRequests();
         if (hpos >= 0xD && hpos <= 0x13 && (hpos & 1))
         {
            const int channel = (hpos - 0xD) / 2;
            unsigned int address;
            if (((dma >> channel) & 1) && audio.DmaSlot(channel, address))
            {
               fetches[channel].push_back(address);
               Raise(audio.WriteData(channel, memory[(address / 2) & 0xFFFF], dma, intreq));
            }
         }
         Raise(audio.Tick(dma, intreq));
         if (++hpos == CCK_PER_LINE)
            hpos = 0;
      }
      void Run(unsigned int cck)
      {
         for (unsigned int i = 0; i < cck; i++)
            Tick();
      }
      // Run until the channel plays its first byte
      bool RunUntilPlaying(int channel)
      {
         for (int i = 0; i < 2000; i++)
         {
            if (audio.GetState(channel) == PaulaAudio::HIGH)
               return true;
            Tick();
         }
         return false;
      }
   };
}

// The bytes are played in order (high byte first), AUDxPER color clocks each, and the block loops
TEST(PaulaAudio, Dma_PlaysEachByteForOnePeriod)
{
   PaulaRig rig;
   rig.memory[0x800] = 0x1122;
   rig.memory[0x801] = 0x8344;
   rig.Setup(0, 0x1000, 2, 200);
   rig.dma = 1;
   ASSERT_TRUE(rig.RunUntilPlaying(0));

   const int expected[4] = { 0x11, 0x22, 0x83 - 256, 0x44 };
   for (int loop = 0; loop < 5; loop++)
   {
      for (int i = 0; i < 4; i++)
      {
         for (int cck = 0; cck < 200; cck++)
         {
            ASSERT_EQ(rig.audio.GetSample(0), expected[i]) << "loop " << loop << " byte " << i << " cck " << cck;
            rig.Tick();
         }
      }
   }
}

// One word is fetched every 2 periods, not one per line. The very first fetch is a dummy one.
TEST(PaulaAudio, Dma_FetchRateFollowsPeriod)
{
   PaulaRig rig;
   rig.Setup(1, 0x2000, 8, 428);
   rig.dma = 2;
   ASSERT_TRUE(rig.RunUntilPlaying(1));
   ASSERT_EQ(rig.fetches[1].size(), 2u);
   EXPECT_EQ(rig.fetches[1][1], 0x2000u);

   rig.fetches[1].clear();
   rig.Run(100 * 2 * 428);
   EXPECT_NEAR(static_cast<double>(rig.fetches[1].size()), 100.0, 1.0);
   for (size_t i = 0; i < rig.fetches[1].size(); i++)
      ASSERT_EQ(rig.fetches[1][i], 0x2000u + 2 * ((i + 1) % 8)) << i;
}

// One interrupt when the block starts, then one for each block
TEST(PaulaAudio, Dma_OneInterruptPerBlock)
{
   PaulaRig rig;
   rig.Setup(2, 0x1000, 16, 300);
   rig.dma = 4;
   ASSERT_TRUE(rig.RunUntilPlaying(2));
   EXPECT_EQ(rig.nb_int[2], 1);
   rig.Run(10 * 16 * 2 * 300);
   EXPECT_EQ(rig.nb_int[2], 11);
   EXPECT_EQ(rig.nb_int[0] + rig.nb_int[1] + rig.nb_int[3], 0);
}

// Location and length written after the start interrupt are used for the next block : this is how
// every player loops on a part of an instrument.
TEST(PaulaAudio, Dma_NewLocationIsUsedForTheNextBlock)
{
   PaulaRig rig;
   rig.Setup(0, 0x1000, 4, 200);
   rig.dma = 1;
   ASSERT_TRUE(rig.RunUntilPlaying(0));
   rig.Setup(0, 0x3000, 2, 200);
   rig.Run(20 * 2 * 200);

   const std::vector<unsigned int> expected = { 0x1000, 0x1002, 0x1004, 0x1006, 0x3000, 0x3002, 0x3000, 0x3002 };
   ASSERT_GT(rig.fetches[0].size(), expected.size() + 1);
   for (size_t i = 0; i < expected.size(); i++)
      EXPECT_EQ(rig.fetches[0][i + 1], expected[i]) << i;
}

// One word blocks : silent loop used by the ProTracker instruments without repeat
TEST(PaulaAudio, Dma_OneWordBlock)
{
   PaulaRig rig;
   rig.memory[0x800] = 0x1020;
   rig.Setup(0, 0x1000, 1, 300);
   rig.dma = 1;
   ASSERT_TRUE(rig.RunUntilPlaying(0));
   const int interrupts = rig.nb_int[0];
   rig.Run(10 * 2 * 300);
   for (size_t i = 1; i < rig.fetches[0].size(); i++)
      ASSERT_EQ(rig.fetches[0][i], 0x1000u);
   EXPECT_NEAR(rig.nb_int[0] - interrupts, 10, 1);
}

// AUDxLEN = 0 : 65536 words. The interrupt comes when the last word of the block starts
TEST(PaulaAudio, Dma_LengthZeroIs65536Words)
{
   PaulaRig rig;
   rig.Setup(0, 0, 0, 124);
   rig.dma = 1;
   ASSERT_TRUE(rig.RunUntilPlaying(0));
   rig.Run(65535u * 2 * 124 - 10);
   EXPECT_EQ(rig.nb_int[0], 1);
   rig.Run(20);
   EXPECT_EQ(rig.nb_int[0], 2);
}

// There is only one DMA slot per line : 124 is the shortest period. Below, words are played twice.
TEST(PaulaAudio, Dma_ShortestPeriod)
{
   PaulaRig rig;
   rig.Setup(3, 0x1000, 1000, 124);
   rig.dma = 8;
   ASSERT_TRUE(rig.RunUntilPlaying(3));
   rig.fetches[3].clear();
   rig.Run(200 * 248);
   EXPECT_NEAR(static_cast<double>(rig.fetches[3].size()), 200.0, 1.0);

   rig.audio.SetPeriod(3, 80);
   rig.Run(1000);
   rig.fetches[3].clear();
   rig.Run(100 * CCK_PER_LINE);
   EXPECT_LE(rig.fetches[3].size(), 100u);
}

// DMA off : the current word is finished, then the channel stops
TEST(PaulaAudio, Dma_Off)
{
   PaulaRig rig;
   rig.auto_ack = false;
   rig.Setup(0, 0x1000, 4, 200);
   rig.dma = 1;
   ASSERT_TRUE(rig.RunUntilPlaying(0));
   rig.Run(10);
   rig.dma = 0;
   rig.Run(380);
   EXPECT_EQ(rig.audio.GetState(0), PaulaAudio::LOW);
   rig.Run(20);
   EXPECT_EQ(rig.audio.GetState(0), PaulaAudio::IDLE);
}

// A new note : DMA off, long enough, then on. It starts again from the new location.
TEST(PaulaAudio, Dma_Restart)
{
   PaulaRig rig;
   rig.auto_ack = false;
   rig.Setup(0, 0x1000, 100, 200);
   rig.dma = 1;
   rig.Run(5000);
   rig.dma = 0;
   rig.Run(500);
   rig.Setup(0, 0x4000, 100, 200);
   rig.fetches[0].clear();
   rig.dma = 1;
   ASSERT_TRUE(rig.RunUntilPlaying(0));
   ASSERT_EQ(rig.fetches[0].size(), 2u);
   EXPECT_EQ(rig.fetches[0][1], 0x4000u);
}

// CPU driven channel : one interrupt for each word used
TEST(PaulaAudio, Manual)
{
   PaulaRig rig;
   rig.auto_ack = false;
   rig.Setup(0, 0, 0, 150);
   rig.Raise(rig.audio.WriteData(0, 0x7F81, 0, rig.intreq));
   EXPECT_EQ(rig.nb_int[0], 1);
   EXPECT_EQ(rig.audio.GetSample(0), 127);
   rig.Run(151);
   EXPECT_EQ(rig.audio.GetSample(0), -127);

   // Next word is ready, interrupt acknowledged : it goes on
   rig.intreq = 0;
   rig.Raise(rig.audio.WriteData(0, 0x0102, 0, rig.intreq));
   rig.Run(150);
   EXPECT_EQ(rig.nb_int[0], 2);
   EXPECT_EQ(rig.audio.GetSample(0), 1);

   // No answer to the interrupt : it stops
   rig.Run(300);
   EXPECT_EQ(rig.audio.GetState(0), PaulaAudio::IDLE);
   EXPECT_EQ(rig.nb_int[0], 2);
}

// The volume chops the output : mean value = sample * volume / 64
TEST(PaulaAudio, Volume)
{
   PaulaRig rig;
   rig.memory[0x800] = 0x6464;     // 100, 100
   const unsigned short volumes[] = { 0, 1, 17, 32, 63, 64, 0x7F, 0x40 };
   for (unsigned short volume : volumes)
   {
      rig.Setup(0, 0x1000, 1, 256, volume);
      rig.dma = 1;
      ASSERT_TRUE(rig.RunUntilPlaying(0));
      long sum = 0;
      for (int i = 0; i < 64 * 10; i++)
      {
         rig.Tick();
         ASSERT_TRUE(rig.audio.GetLeft() == 0 || rig.audio.GetLeft() == 100);
         sum += rig.audio.GetLeft();
      }
      EXPECT_EQ(sum, 100 * 10 * (volume & 0x40 ? 64 : volume)) << volume;
   }
}

// Left : channels 0 and 3. Right : channels 1 and 2.
TEST(PaulaAudio, Stereo)
{
   const bool left[4] = { true, false, false, true };
   for (int channel = 0; channel < 4; channel++)
   {
      PaulaRig rig;
      rig.memory[0x800] = 0x5050;
      rig.Setup(channel, 0x1000, 1, 300);
      rig.dma = 1 << channel;
      ASSERT_TRUE(rig.RunUntilPlaying(channel));
      EXPECT_EQ(rig.audio.GetLeft(), left[channel] ? 0x50 : 0) << channel;
      EXPECT_EQ(rig.audio.GetRight(), left[channel] ? 0 : 0x50) << channel;
   }
}

// Channel 0 drives the volume of the channel 1, and is silent
TEST(PaulaAudio, AttachVolume)
{
   PaulaRig rig;
   rig.memory[0x800] = 0x0010;
   rig.memory[0x801] = 0x0030;
   rig.Setup(0, 0x1000, 2, 500);
   rig.audio.SetAdkCon(0x01);
   rig.dma = 1;
   ASSERT_TRUE(rig.RunUntilPlaying(0));
   EXPECT_EQ(rig.audio.GetVolume(1), 0x10u);
   EXPECT_EQ(rig.audio.GetLeft(), 0);
   rig.Run(1000);
   EXPECT_EQ(rig.audio.GetVolume(1), 0x30u);
   rig.Run(1000);
   EXPECT_EQ(rig.audio.GetVolume(1), 0x10u);
}

// Channel 2 drives the period of the channel 3
TEST(PaulaAudio, AttachPeriod)
{
   PaulaRig rig;
   rig.memory[0x800] = 0x0200;
   rig.memory[0x801] = 0x0300;
   rig.Setup(2, 0x1000, 2, 500);
   rig.audio.SetAdkCon(0x40);
   rig.dma = 4;
   ASSERT_TRUE(rig.RunUntilPlaying(2));
   rig.Run(500);
   EXPECT_EQ(rig.audio.GetPeriod(3), 0x200);
   rig.Run(1000);
   EXPECT_EQ(rig.audio.GetPeriod(3), 0x300);
   EXPECT_EQ(rig.audio.GetRight(), 0);
}

// Both : words are used in turn for the volume, then for the period
TEST(PaulaAudio, AttachBoth)
{
   PaulaRig rig;
   rig.memory[0x800] = 0x0020;     // Volume
   rig.memory[0x801] = 0x0234;     // Period
   rig.Setup(0, 0x1000, 2, 500);
   rig.audio.SetAdkCon(0x11);
   rig.dma = 1;
   ASSERT_TRUE(rig.RunUntilPlaying(0));
   for (int i = 0; i < 4; i++)
   {
      EXPECT_EQ(rig.audio.GetVolume(1), 0x20u);
      rig.Run(500);
      EXPECT_EQ(rig.audio.GetPeriod(1), 0x234);
      rig.Run(500);
   }
}

////////////////////////////////////////////////////////////
// Whole machine : registers, chip RAM, Agnus slots and INTREQ
namespace
{
   class AudioMachine
   {
   public:
      AudioMachine()
      {
         memset(engine_.GetRam(), 0, 512 * 1024);
         const unsigned char loop[] = { 0x60, 0xFE };     // BRA.S *
         engine_.RunOpcode(loop, sizeof(loop), 1);
      }
      Motherboard* Mb() { return engine_.GetMotherboard(); }
      Paula* GetPaula() { return Mb()->GetPaula(); }
      void Write(unsigned short reg, unsigned short data) { Mb()->GetBus()->SetRGA(reg, data); }
      unsigned char* Ram() { return engine_.GetRam(); }
      void Run(unsigned int cck) { for (unsigned int i = 0; i < cck; i++) Mb()->Tick(); }
   private:
      TestEngineCpu engine_;
   };
}

// A square wave played by the DMA from chip RAM has the frequency given by the period
TEST(PaulaAudio, Machine_Frequency)
{
   AudioMachine machine;
   for (int i = 0; i < 32; i++)
      machine.Ram()[0x10000 + i] = i < 16 ? 0x7F : 0x81;
   machine.Write(0xA0, 0x0001);     // AUD0LC
   machine.Write(0xA2, 0x0000);
   machine.Write(0xA4, 16);         // AUD0LEN
   machine.Write(0xA6, 428);        // AUD0PER : C-2, 8287 bytes / s
   machine.Write(0xA8, 64);         // AUD0VOL
   machine.Write(0x96, 0x8201);     // DMACON
   machine.Run(2000);

   int edges = 0;
   int last = machine.GetPaula()->GetAudio().GetLeft();
   for (int i = 0; i < 100 * 32 * 428; i++)
   {
      machine.Mb()->Tick();
      const int left = machine.GetPaula()->GetAudio().GetLeft();
      ASSERT_TRUE(left == 127 || left == -127);
      if (last < 0 && left > 0) edges++;
      last = left;
   }
   EXPECT_EQ(edges, 100);
   EXPECT_TRUE(machine.GetPaula()->GetIntReqR() & AUD0);
}

// AUDxDAT written by the CPU plays a sound too
TEST(PaulaAudio, Machine_Manual)
{
   AudioMachine machine;
   machine.Write(0xB6, 200);        // AUD1PER
   machine.Write(0xB8, 64);         // AUD1VOL
   machine.Write(0xBA, 0x4030);     // AUD1DAT
   EXPECT_EQ(machine.GetPaula()->GetAudio().GetRight(), 0x40);
   EXPECT_TRUE(machine.GetPaula()->GetIntReqR() & (AUD0 << 1));
   machine.Run(201);
   EXPECT_EQ(machine.GetPaula()->GetAudio().GetRight(), 0x30);
}

// Channels need their own enable bit and DMAEN
TEST(PaulaAudio, Machine_DmaEnable)
{
   AudioMachine machine;
   machine.Write(0xA4, 16);
   machine.Write(0xA6, 200);
   machine.Write(0x96, 0x8001);     // AUD0EN only
   machine.Run(5000);
   EXPECT_EQ(machine.GetPaula()->GetAudio().GetState(0), PaulaAudio::IDLE);
   machine.Write(0x96, 0x8200);     // DMAEN
   machine.Run(5000);
   EXPECT_NE(machine.GetPaula()->GetAudio().GetState(0), PaulaAudio::IDLE);
}

// ADKCON : bits 0 to 14 can be written
TEST(PaulaAudio, Machine_AdkCon)
{
   AudioMachine machine;
   machine.Write(0x9E, 0xFFFF);
   EXPECT_EQ(machine.GetPaula()->GetAdkCon(), 0x7FFF);
   machine.Write(0x9E, 0x7FFE);
   EXPECT_EQ(machine.GetPaula()->GetAdkCon(), 0x0001);
}
