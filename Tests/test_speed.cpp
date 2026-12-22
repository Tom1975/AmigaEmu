// Emulation speed : length of the frames, and pace compared to the real time

#include <cstdint>
#include <random>

#include "gtest/gtest.h"
#include "AudioOutput.h"
#include "SpeedControl.h"
#include "TestEngineCpu.h"

namespace
{
   const int64_t SECOND = 1000000000;

   // Runs slices of emulation on a simulated host : returns the time needed for the given emulated time
   double RealTime(SpeedControl& control, double emulated_seconds, int64_t slice_cost, int64_t max_oversleep = 0)
   {
      std::mt19937 random(1234);
      const uint64_t slice = 17734;
      const uint64_t count = static_cast<uint64_t>(emulated_seconds * PAL_CCK_FREQUENCY / slice);
      int64_t now = 5 * SECOND;
      control.Advance(0, now);
      const int64_t start = now;
      for (uint64_t i = 0; i < count; i++)
      {
         now += slice_cost;
         const int64_t wait = control.Advance(slice, now);
         EXPECT_GE(wait, 0);
         if (wait > 0)
            now += wait + (max_oversleep ? static_cast<int64_t>(random() % max_oversleep) : 0);
      }
      return static_cast<double>(now - start) / SECOND;
   }
}

TEST(SpeedControl, RealSpeed)
{
   SpeedControl control;
   EXPECT_EQ(control.GetSpeed(), 100);
   EXPECT_NEAR(RealTime(control, 60.0, SECOND / 1000), 60.0, 0.02);
   EXPECT_NEAR(control.GetMeasuredSpeed(), 100, 1);
}

TEST(SpeedControl, OtherSpeeds)
{
   const int speeds[] = { 25, 50, 75, 150, 200, 400 };
   for (int speed : speeds)
   {
      SpeedControl control;
      control.SetSpeed(speed);
      EXPECT_NEAR(RealTime(control, 20.0, SECOND / 10000), 20.0 * 100 / speed, 0.05) << speed;
      EXPECT_NEAR(control.GetMeasuredSpeed(), speed, speed * 0.02) << speed;
   }
}

// A sleep that is always too long (Windows : up to 15 ms) does not slow down the emulation
TEST(SpeedControl, LateWakeUpsDoNotAddUp)
{
   SpeedControl control;
   EXPECT_NEAR(RealTime(control, 60.0, SECOND / 1000, 15 * SECOND / 1000), 60.0, 0.05);
}

TEST(SpeedControl, Unlimited)
{
   SpeedControl control;
   control.SetSpeed(SpeedControl::UNLIMITED);
   EXPECT_NEAR(RealTime(control, 20.0, SECOND / 1000), 20.0 * PAL_CCK_FREQUENCY / 17734 / 1000, 0.01);
   EXPECT_NEAR(control.GetMeasuredSpeed(), 500, 5);
}

TEST(SpeedControl, Limits)
{
   SpeedControl control;
   control.SetSpeed(10);
   EXPECT_EQ(control.GetSpeed(), 25);
   control.SetSpeed(5000);
   EXPECT_EQ(control.GetSpeed(), 1000);
   control.SetSpeed(SpeedControl::UNLIMITED);
   EXPECT_EQ(control.GetSpeed(), 0);
}

// After a long stop of the host, the lost time is not caught up at full speed
TEST(SpeedControl, NoCatchUpAfterAStop)
{
   SpeedControl control;
   control.Advance(0, 0);
   EXPECT_EQ(control.Advance(35469, 20 * SECOND), 0);
   EXPECT_NEAR(static_cast<double>(control.Advance(35469, 20 * SECOND)), 0.01 * SECOND, 1e5);
}

// One Tick is one color clock. PAL non interlaced frame : 313 lines of 227 color clocks, 49.92 Hz
TEST(SpeedControl, Machine_FrameLength)
{
   TestEngineCpu engine;
   const unsigned char loop[] = { 0x60, 0xFE };
   engine.RunOpcode(loop, sizeof(loop), 1);
   Motherboard* mb = engine.GetMotherboard();

   auto next_frame = [mb]()
   {
      const unsigned long long start = mb->GetCckCount();
      do { mb->Tick(); } while (mb->GetAgnus()->GetVerticalPos() != 0 || mb->GetAgnus()->GetHorizontalPos() != 0);
      return mb->GetCckCount() - start;
   };
   next_frame();
   EXPECT_EQ(next_frame(), 313u * 227u);
   EXPECT_EQ(next_frame(), 313u * 227u);

   // Interlace : long and short frames in turn
   mb->GetBus()->SetRGA(0x100, 0x0004);
   next_frame();
   const unsigned long long a = next_frame();
   const unsigned long long b = next_frame();
   EXPECT_EQ(a + b, 625u * 227u);
}
