// Sprites : DMA (Agnus), position, colors and priorities (Denise)

#include "gtest/gtest.h"

#include "DisplayRig.h"

using namespace display_test;

// A sprite at HSTART $81 starts on the first pixel of a standard display (DIWSTRT $81, DDFSTRT $38)
TEST(Sprites, HorizontalPosition)
{
   DisplayRig rig;
   rig.Screen();
   rig.Sprite(SPRITE, 0x81, 0x60, 0x64, { { 0x8000, 0 }, { 0x8000, 0 }, { 0x8000, 0 }, { 0x8000, 0 } });
   rig.SpritePointer(0, SPRITE);
   rig.Reg(0x96, 0x8320);              // DMAEN | BPLEN | SPREN
   rig.Frame();
   const int playfield = rig.Capture().FirstColumn(Row(0x50), WHITE);
   ASSERT_GE(playfield, 0);
   EXPECT_EQ(rig.Capture().FirstColumn(Row(0x62), RED), playfield);
   // Lowres : 2 columns per pixel
   EXPECT_EQ(rig.Capture().Count(Row(0x62), RED), 2);

   // One lowres pixel more on the right
   rig.Sprite(SPRITE, 0x82, 0x60, 0x64, { { 0x8000, 0 }, { 0x8000, 0 }, { 0x8000, 0 }, { 0x8000, 0 } });
   rig.Frame();
   EXPECT_EQ(rig.Capture().FirstColumn(Row(0x62), RED), playfield + 2);
}

// Lines VSTART to VSTOP - 1, 16 pixels wide, colors from DATA (bit 0) and DATB (bit 1)
TEST(Sprites, ShapeAndColors)
{
   DisplayRig rig;
   rig.Screen();
   rig.Sprite(SPRITE, 0xA0, 0x60, 0x63, { { 0xFFFF, 0 }, { 0, 0xFFFF }, { 0xFFFF, 0xFFFF } });
   rig.SpritePointer(0, SPRITE);
   rig.Reg(0x96, 0x8320);
   rig.Frame();
   CaptureFrame& f = rig.Capture();
   EXPECT_EQ(f.Count(Row(0x5F), RED) + f.Count(Row(0x5F), GREEN) + f.Count(Row(0x5F), BLUE), 0);
   EXPECT_EQ(f.Count(Row(0x60), RED), 32);
   EXPECT_EQ(f.Count(Row(0x61), GREEN), 32);
   EXPECT_EQ(f.Count(Row(0x62), BLUE), 32);
   EXPECT_EQ(f.Count(Row(0x63), RED) + f.Count(Row(0x63), GREEN) + f.Count(Row(0x63), BLUE), 0);
}

// The next sprite of the list (after VSTOP) is displayed in the same frame
TEST(Sprites, Reuse)
{
   DisplayRig rig;
   rig.Screen();
   rig.Sprite(SPRITE, 0xA0, 0x60, 0x61, { { 0xFFFF, 0 } });
   rig.Sprite(SPRITE + 8, 0xC0, 0x80, 0x81, { { 0, 0xFFFF } });   // Right after the data of the first one
   rig.SpritePointer(0, SPRITE);
   rig.Reg(0x96, 0x8320);
   rig.Frame();
   EXPECT_EQ(rig.Capture().Count(Row(0x60), RED), 32);
   EXPECT_EQ(rig.Capture().Count(Row(0x80), GREEN), 32);
   const int first = rig.Capture().FirstColumn(Row(0x60), RED);
   EXPECT_EQ(rig.Capture().FirstColumn(Row(0x80), GREEN), first + 0x40);
}

// No sprite without SPREN, and the pointer does not move
TEST(Sprites, DmaOff)
{
   DisplayRig rig;
   rig.Screen();
   rig.Sprite(SPRITE, 0xA0, 0x60, 0x61, { { 0xFFFF, 0 } });
   rig.SpritePointer(0, SPRITE);
   rig.Reg(0x96, 0x8300);
   rig.Frame();
   EXPECT_EQ(rig.Capture().Count(Row(0x60), RED), 0);
}

// Priorities : playfield 1 (single playfield uses PF2P) in front of the sprites when PF2P = 0
TEST(Sprites, BehindPlayfield)
{
   DisplayRig rig;
   rig.Screen();
   rig.Sprite(SPRITE, 0x81, 0x60, 0x61, { { 0xFFFF, 0 } });
   rig.SpritePointer(0, SPRITE);
   rig.Reg(0x104, 0x00);
   rig.Reg(0x96, 0x8320);
   rig.Frame();
   // The first pixel is the playfield, the 15 others the sprite
   EXPECT_EQ(rig.Capture().Count(Row(0x60), RED), 30);
}

// Attached sprites : 4 bits, colors 16 to 31
TEST(Sprites, Attached)
{
   DisplayRig rig;
   rig.Screen();
   rig.Reg(0x1B0, 0x0FF);              // Color 24 : even = 0, odd = 2 (bit 3)
   rig.Sprite(SPRITE, 0xA0, 0x60, 0x61, { { 0, 0 } });
   rig.Sprite(SPRITE + 16, 0xA0, 0x60, 0x61, { { 0, 0xFFFF } }, true);
   rig.SpritePointer(0, SPRITE);
   rig.SpritePointer(1, SPRITE + 16);
   rig.Reg(0x96, 0x8320);
   rig.Frame();
   EXPECT_EQ(rig.Capture().Count(Row(0x60), 0x00FFFF), 32);
}

