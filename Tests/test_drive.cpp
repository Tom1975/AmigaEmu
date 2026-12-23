// Drive signals seen by CIA-A : RDY (motor at speed, identification)

#include "gtest/gtest.h"
#include "DiskController.h"

namespace
{
   // CIA-B PRB : /MTR, /SEL3, /SEL2, /SEL1, /SEL0, /SIDE, DIR, /STEP. The motor is latched by the drive on /SELx
   void Select(DiskController& controller, int drive, bool motor)
   {
      controller.SetCmd(0xFF, 0xFF);
      controller.SetCmd(motor ? 0x7F : 0xFF, 0xFF);
      controller.SetCmd((motor ? 0x7F : 0xFF) & ~(0x08 << drive), 0xFF);
   }
}

// RDY is asserted about 360 ms after the motor is switched on, and released when it stops
TEST(Drive, ReadyAfterSpinUp)
{
   DiskController controller;
   controller.Init(nullptr, nullptr);
   Select(controller, 0, true);
   EXPECT_FALSE(controller.GetRDY());
   for (unsigned int i = 0; i < DiskDrive::SPIN_UP_TICKS - 1; i++)
      controller.Spin();
   EXPECT_FALSE(controller.GetRDY());
   controller.Spin();
   EXPECT_TRUE(controller.GetRDY());

   Select(controller, 0, false);
   EXPECT_FALSE(controller.GetRDY());
}

// Only DF0 is connected : nothing answers on DF1, even with its motor on
TEST(Drive, AbsentDrive)
{
   DiskController controller;
   controller.Init(nullptr, nullptr);
   Select(controller, 1, true);
   for (unsigned int i = 0; i < DiskDrive::SPIN_UP_TICKS; i++)
      controller.Spin();
   EXPECT_FALSE(controller.GetRDY());
}

// No drive selected, or an absent drive selected : the signal lines stay high (not asserted)
TEST(Drive, LinesNotDriven)
{
   DiskController controller;
   controller.Init(nullptr, nullptr);
   controller.SetCmd(0xFF, 0xFF);
   EXPECT_FALSE(controller.GetCHNG());
   EXPECT_FALSE(controller.GetTRK0());

   Select(controller, 2, false);
   EXPECT_FALSE(controller.GetCHNG());
   EXPECT_FALSE(controller.GetTRK0());

   // DF0 without disk : disk changed, head on track 0
   Select(controller, 0, false);
   EXPECT_TRUE(controller.GetCHNG());
   EXPECT_TRUE(controller.GetTRK0());
}
