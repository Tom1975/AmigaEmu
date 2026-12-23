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
