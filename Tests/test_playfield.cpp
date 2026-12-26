// Playfield : where the bitplane pixels are on screen (DDFSTRT / DDFSTOP, DIWSTRT / DIWSTOP)

#include "gtest/gtest.h"

#include "DisplayRig.h"

using namespace display_test;

namespace
{
   // Column of the first pixel of a standard display (DIWSTRT $xx81) : the reference for all positions
   const int FIRST_COLUMN = 192;
}

// 320 lowres pixels from DDFSTRT $38
TEST(Playfield, Lowres320)
{
   DisplayRig rig;
   rig.Playfield(0x1200, 0x38, 0xD0, 0x2C81, 0x2CC1);
   rig.Frame();
   EXPECT_EQ(rig.Capture().FirstColumn(Row(0x80), WHITE), FIRST_COLUMN);
   EXPECT_EQ(rig.Capture().Count(Row(0x80), WHITE), 640);
}

// 640 hires pixels from DDFSTRT $3C : same place on screen
TEST(Playfield, Hires640)
{
   DisplayRig rig;
   rig.Playfield(0x9200, 0x3C, 0xD4, 0x2C81, 0x2CC1);
   rig.Frame();
   EXPECT_EQ(rig.Capture().FirstColumn(Row(0x80), WHITE), FIRST_COLUMN);
   EXPECT_EQ(rig.Capture().Count(Row(0x80), WHITE), 640);
}

// A narrower display window hides the pixels fetched outside of it
TEST(Playfield, HorizontalWindow)
{
   DisplayRig rig;
   rig.Playfield(0x1200, 0x38, 0xD0, 0x2C91, 0x2CB1);
   rig.Frame();
   EXPECT_EQ(rig.Capture().FirstColumn(Row(0x80), WHITE), FIRST_COLUMN + 16 * 2);
   EXPECT_EQ(rig.Capture().Count(Row(0x80), WHITE), (0x1B1 - 0x91) * 2);
}

// Bitplane DMA and display from VSTART (included) to VSTOP (excluded)
TEST(Playfield, VerticalWindow)
{
   DisplayRig rig;
   rig.Playfield(0x1200, 0x38, 0xD0, 0x4081, 0xA0C1);
   rig.Frame();
   EXPECT_EQ(rig.Capture().Count(Row(0x3F), WHITE), 0);
   EXPECT_EQ(rig.Capture().Count(Row(0x40), WHITE), 640);
   EXPECT_EQ(rig.Capture().Count(Row(0x9F), WHITE), 640);
   EXPECT_EQ(rig.Capture().Count(Row(0xA0), WHITE), 0);
}

// Overscan : DIWSTOP below $80 is in the lines $100-$17F (V8 = not V7)
TEST(Playfield, VerticalWindowPastLine255)
{
   DisplayRig rig;
   rig.Playfield(0x1200, 0x38, 0xD0, 0x2C81, 0x10C1);
   rig.Frame();
   EXPECT_EQ(rig.Capture().Count(Row(0x10F), WHITE), 640);
   EXPECT_EQ(rig.Capture().Count(Row(0x110), WHITE), 0);
}

// Sprites are hidden out of the display window
TEST(Sprites, ClippedByWindow)
{
   DisplayRig rig;
   rig.Playfield(0x1200, 0x38, 0xD0, 0x2C91, 0x2CB1, 0);
   rig.Reg(0x1A2, 0xF00);
   rig.Sprite(SPRITE, 0x89, 0x60, 0x61, { { 0xFFFF, 0 } });     // 8 pixels left of the window
   rig.SpritePointer(0, SPRITE);
   rig.Reg(0x96, 0x8320);
   rig.Frame();
   EXPECT_EQ(rig.Capture().FirstColumn(Row(0x60), RED), FIRST_COLUMN + 16 * 2);
   EXPECT_EQ(rig.Capture().Count(Row(0x60), RED), 16);
}

// BPLCON1 : playfield 1 (odd planes) delayed by PF1H lowres pixels, the display window does not move
TEST(Playfield, ScrollDelayLowres)
{
   DisplayRig rig;
   rig.Playfield(0x1200, 0x38, 0xD0, 0x2C81, 0x2CC1);
   rig.Reg(0x102, 0x0003);
   rig.Frame();
   EXPECT_EQ(rig.Capture().FirstColumn(Row(0x80), WHITE), FIRST_COLUMN + 3 * 2);
   EXPECT_EQ(rig.Capture().Count(Row(0x80), WHITE), 640 - 3 * 2);
}

// PF2H only delays the even planes : a single plane does not move
TEST(Playfield, ScrollDelayOtherPlayfield)
{
   DisplayRig rig;
   rig.Playfield(0x1200, 0x38, 0xD0, 0x2C81, 0x2CC1);
   rig.Reg(0x102, 0x00F0);
   rig.Frame();
   EXPECT_EQ(rig.Capture().FirstColumn(Row(0x80), WHITE), FIRST_COLUMN);
}

// High resolution : the delay is still in lowres pixels (two hires pixels)
TEST(Playfield, ScrollDelayHires)
{
   DisplayRig rig;
   rig.Playfield(0x9200, 0x3C, 0xD4, 0x2C81, 0x2CC1);
   rig.Reg(0x102, 0x0005);
   rig.Frame();
   EXPECT_EQ(rig.Capture().FirstColumn(Row(0x80), WHITE), FIRST_COLUMN + 5 * 2);
}

// The standard screen is in the middle of the picture of the monitor, with a border all around
TEST(Playfield, CenteredOnTheMonitor)
{
   DisplayRig rig;
   rig.Playfield(0x1200, 0x38, 0xD0, 0x2C81, 0x2CC1);
   rig.Frame();
   const int first = rig.Capture().FirstColumn(Row(0x80), WHITE);
   ASSERT_EQ(rig.Capture().Count(Row(0x80), WHITE), 640);
   const int left = first - MonitorPicture::LEFT;
   const int right = MonitorPicture::LEFT + MonitorPicture::WIDTH - (first + 640);
   EXPECT_EQ(left, right);
   EXPECT_GT(left, 0);
   // Lines $2C to $12B
   EXPECT_GT(static_cast<int>(Row(0x2C)), MonitorPicture::TOP);
   EXPECT_LT(static_cast<int>(Row(0x12C)), MonitorPicture::TOP + MonitorPicture::HEIGHT);
}

// A line in high resolution must not move the low resolution lines after it (Shadow of the Beast, started from the DOS)
TEST(Playfield, LowresAfterHires)
{
   for (int groups = 0; groups < 4; groups++)
   {
      DisplayRig rig;
      rig.Playfield(0x1200, 0x38, 0xD0, 0x2C81, 0x2CC1);
      rig.Reg(0x100, 0x9200);
      rig.GoTo(15, 40 + groups * 4);
      rig.Reg(0x100, 0x1200);
      rig.Frame();
      EXPECT_EQ(rig.Capture().FirstColumn(Row(0x80), WHITE), FIRST_COLUMN) << groups;
      EXPECT_EQ(rig.Capture().Count(Row(0x80), WHITE), 640) << groups;
   }
}

// Border made by the Copper, like the sky of Shadow of the Beast : COLOR00 changed at both sides of the display window
// (DIW $90 to $1B0). The color changes at the position of the beam, not on the pixels before
TEST(Playfield, CopperColorPosition)
{
   DisplayRig rig;
   rig.Playfield(0x6600, 0x38, 0xD0, 0x2C90, 0xF4B0, 0);
   for (unsigned int plane = 1; plane < 6; plane++)
   {
      rig.Reg(0xE0 + plane * 4, PLANES >> 16);
      rig.Reg(0xE2 + plane * 4, PLANES & 0xFFFF);
   }
   const unsigned int LIST = 0x10000;
   const unsigned short list[] = {
      0x0180, 0x0000,
      0x8041, 0xFFFE, 0x0180, 0x0F00,     // Written at $48 : planes 5 and 6 take $42 and $46
      0x80D1, 0xFFFE, 0x0180, 0x0000,     // Written at $D8
      0xFFFF, 0xFFFE };
   for (size_t i = 0; i < sizeof(list) / sizeof(list[0]); i++)
      rig.Word(LIST + static_cast<unsigned int>(i) * 2, list[i]);
   rig.Reg(0x80, LIST >> 16);
   rig.Reg(0x82, LIST & 0xFFFF);
   rig.Reg(0x96, 0x8280);
   rig.Frame();
   rig.Frame();
   EXPECT_EQ(rig.Capture().FirstColumn(Row(0x80), RED), FIRST_COLUMN + (0x90 - 0x81) * 2);
   EXPECT_EQ(rig.Capture().Count(Row(0x80), RED), (0x1B0 - 0x90) * 2);
   EXPECT_EQ(rig.Capture().Count(Row(0x81), RED), 0);
}
