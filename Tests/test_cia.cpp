// CIA 8520 : timers (they give the tempo of many music players), ports, power led / audio filter

#include "gtest/gtest.h"
#include "TestEngineCpu.h"

namespace
{
   // The CIA of a motherboard, clocked by hand
   class CiaRig
   {
   public:
      CiaRig()
      {
         const unsigned char loop[] = { 0x60, 0xFE };     // BRA.S *
         engine_.RunOpcode(loop, sizeof(loop), 1);
         Cia()->Reset();
      }
      CIA8520* Cia() { return engine_.GetMotherboard()->GetCiaB(); }
      Motherboard* Mb() { return engine_.GetMotherboard(); }

      void SetTimerA(unsigned short value) { Cia()->Out(4, value & 0xFF); Cia()->Out(5, value >> 8); }
      void SetTimerB(unsigned short value) { Cia()->Out(6, value & 0xFF); Cia()->Out(7, value >> 8); }
      // E clocks until one of these ICR bits is set
      int TicksUntil(unsigned char icr_bits, int limit = 200000)
      {
         for (int i = 1; i <= limit; i++)
         {
            Cia()->Tick();
            if (Cia()->In(0xD) & icr_bits)
               return i;
         }
         return -1;
      }
   private:
      TestEngineCpu engine_;
   };
}

// Continuous mode : the timer is reloaded, the period is latch + 1
TEST(Cia, TimerA_Continuous)
{
   CiaRig rig;
   rig.SetTimerA(1000);
   rig.Cia()->Out(0xE, 0x11);       // LOAD, START
   for (int i = 0; i < 5; i++)
      ASSERT_EQ(rig.TicksUntil(0x01), 1001) << i;
}

TEST(Cia, TimerB_Continuous)
{
   CiaRig rig;
   rig.SetTimerB(14187);            // 50 Hz : usual tempo of a ProTracker module
   rig.Cia()->Out(0xF, 0x11);
   for (int i = 0; i < 3; i++)
      ASSERT_EQ(rig.TicksUntil(0x02), 14188) << i;
}

// A new latch value is used from the next underflow
TEST(Cia, Timer_NewLatch)
{
   CiaRig rig;
   rig.SetTimerA(1000);
   rig.Cia()->Out(0xE, 0x11);
   ASSERT_EQ(rig.TicksUntil(0x01), 1001);
   rig.SetTimerA(500);
   ASSERT_EQ(rig.TicksUntil(0x01), 1001);
   ASSERT_EQ(rig.TicksUntil(0x01), 501);
}

// One-shot : the write of the high byte starts the timer, it stops on underflow
TEST(Cia, Timer_OneShot)
{
   CiaRig rig;
   rig.Cia()->Out(0xE, 0x08);
   rig.SetTimerA(300);
   EXPECT_EQ(rig.Cia()->In(0xE) & 1, 1);
   EXPECT_EQ(rig.TicksUntil(0x01), 301);
   EXPECT_EQ(rig.Cia()->In(0xE) & 1, 0);
   EXPECT_EQ(rig.TicksUntil(0x01, 2000), -1);
}

// Continuous mode : writing the high byte loads the stopped timer, but does not start it
TEST(Cia, Timer_LoadWithoutStart)
{
   CiaRig rig;
   rig.SetTimerA(300);
   EXPECT_EQ(rig.Cia()->In(0xE) & 1, 0);
   EXPECT_EQ(rig.Cia()->In(4) | (rig.Cia()->In(5) << 8), 300);
   EXPECT_EQ(rig.TicksUntil(0x01, 2000), -1);
}

// Timer B counts the underflows of the timer A
TEST(Cia, TimerB_CountsTimerA)
{
   CiaRig rig;
   rig.SetTimerA(99);
   rig.SetTimerB(9);
   rig.Cia()->Out(0xF, 0x51);
   rig.Cia()->Out(0xE, 0x11);
   EXPECT_EQ(rig.TicksUntil(0x02), 1000);
   EXPECT_EQ(rig.TicksUntil(0x02), 1000);
}

// The interrupt goes to Paula only when it is enabled
TEST(Cia, Timer_Interrupt)
{
   CiaRig rig;
   Paula* paula = rig.Mb()->GetPaula();
   rig.SetTimerA(10);
   rig.Cia()->Out(0xE, 0x11);
   for (int i = 0; i < 20; i++) rig.Cia()->Tick();
   EXPECT_FALSE(paula->GetIntReqR() & 0x2000);
   rig.Cia()->In(0xD);
   rig.Cia()->Out(0xD, 0x81);
   for (int i = 0; i < 20; i++) rig.Cia()->Tick();
   EXPECT_TRUE(paula->GetIntReqR() & 0x2000);
}

// CIA-A PA1 low : bright power led, and audio filter. After a reset, the pin is an input (high) : filter off
TEST(Cia, LedAndAudioFilter)
{
   CiaRig rig;
   Motherboard* mb = rig.Mb();
   mb->GetCiaA()->Reset();
   auto run = [mb]() { for (int i = 0; i < 500; i++) mb->Tick(); };
   run();
   EXPECT_FALSE(mb->GetLed());
   EXPECT_FALSE(mb->GetSoundMixer()->GetLedFilter());

   mb->GetCiaA()->Out(0, 0x00);     // PRA first, then DDRA, like the Kickstart
   EXPECT_FALSE(mb->GetLed());
   mb->GetCiaA()->Out(2, 0x03);
   EXPECT_TRUE(mb->GetLed());
   run();
   EXPECT_TRUE(mb->GetSoundMixer()->GetLedFilter());

   mb->GetCiaA()->Out(0, 0x02);
   run();
   EXPECT_FALSE(mb->GetLed());
   EXPECT_FALSE(mb->GetSoundMixer()->GetLedFilter());
}

// FLG : the disk index pulse is short, but it is latched in ICR until the CPU reads it (Shadow of the Beast loader)
TEST(Cia, FlagIsLatched)
{
   CiaRig rig;
   ASSERT_EQ(rig.Cia()->In(0xD) & 0x10, 0);
   rig.Cia()->Flag(true);
   rig.Cia()->Flag(false);
   ASSERT_EQ(rig.Cia()->In(0xD) & 0x10, 0x10);
   ASSERT_EQ(rig.Cia()->In(0xD) & 0x10, 0);      // Cleared by the read

   // Edge triggered : a pin which stays active gives one interrupt
   rig.Cia()->Flag(true);
   ASSERT_EQ(rig.Cia()->In(0xD) & 0x10, 0x10);
   rig.Cia()->Flag(true);
   ASSERT_EQ(rig.Cia()->In(0xD) & 0x10, 0);
}
