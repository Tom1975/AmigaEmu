// Drive signals seen by CIA-A : RDY (motor at speed, identification)

#include "gtest/gtest.h"
#include <vector>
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

namespace
{
   void StepHead(DiskController& controller, bool inwards)
   {
      // DF0 selected, motor on. DIR (bit 1) : 0 towards the center, 1 towards track 0
      const unsigned char base = 0x7F & ~0x08 & ~(inwards ? 0x02 : 0x00);
      controller.SetCmd(base, 0xFF);
      controller.SetCmd(base & ~0x01, 0xFF);
      controller.SetCmd(base, 0xFF);
   }

   Disk* NewDisk(size_t nb_tracks)
   {
      std::vector<unsigned char> adf(nb_tracks * 11 * 512);
      Disk* disk = new Disk;
      EXPECT_TRUE(disk->LoadADF(adf.data(), adf.size()));
      return disk;
   }
}

// The head can go a few cylinders after the last one of the disk : there is nothing to read there, but the disk turns
TEST(Drive, HeadAfterTheLastCylinder)
{
   DiskController controller;
   controller.Init(nullptr, nullptr);
   DiskDrive* drive = controller.GetDiskDrive(0);
   drive->InsertDisk(NewDisk(160));
   Select(controller, 0, true);
   for (int i = 0; i < 100; i++)
      StepHead(controller, true);
   EXPECT_EQ(drive->GetTrack(), DiskDrive::LAST_CYLINDER);
   EXPECT_EQ(drive->ReadAndAdvance(), 0);
   drive->WriteAndAdvance(0x4489);
   EXPECT_EQ(drive->Advance(), 0);
   EXPECT_EQ(drive->GetHeadPosition(), 33u);
   drive->Rotate(Track::DEFAULT_SIZE, true);
   EXPECT_TRUE(drive->GetINDEX());

   // Back on the last cylinder, then on the first one
   for (int i = 0; i < DiskDrive::LAST_CYLINDER - 79; i++)
      StepHead(controller, false);
   EXPECT_EQ(drive->GetTrack(), 79);
   for (int i = 0; i < 100; i++)
      StepHead(controller, false);
   EXPECT_TRUE(controller.GetTRK0());
}

// A step does not change the angle of the disk
TEST(Drive, StepKeepsTheRotation)
{
   DiskController controller;
   controller.Init(nullptr, nullptr);
   DiskDrive* drive = controller.GetDiskDrive(0);
   drive->InsertDisk(NewDisk(160));
   Select(controller, 0, true);
   drive->Rotate(5000, true);
   StepHead(controller, true);
   EXPECT_EQ(drive->GetHeadPosition(), 5000u);
}

// The head moves without a disk : the Kickstart looks for the track 0 of an empty drive
TEST(Drive, StepWithoutDisk)
{
   DiskController controller;
   controller.Init(nullptr, nullptr);
   DiskDrive* drive = controller.GetDiskDrive(0);
   Select(controller, 0, true);
   StepHead(controller, true);
   EXPECT_FALSE(controller.GetTRK0());
   EXPECT_TRUE(controller.GetCHNG());      // Still no disk
   StepHead(controller, false);
   EXPECT_TRUE(controller.GetTRK0());
}

// Image of a single sided disk : nothing on the other side
TEST(Drive, SingleSidedDisk)
{
   DiskController controller;
   controller.Init(nullptr, nullptr);
   DiskDrive* drive = controller.GetDiskDrive(0);
   drive->InsertDisk(NewDisk(80));
   Select(controller, 0, true);
   drive->SetSIDE(true);
   EXPECT_EQ(drive->ReadAndAdvance(), 0);
}
