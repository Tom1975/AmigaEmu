// Collisions between sprites and playfields : CLXCON (what collides), CLXDAT (what did)

#include <initializer_list>

#include "gtest/gtest.h"

#include "DisplayRig.h"
#include "StateArchive.h"

using namespace display_test;

namespace
{
   const unsigned int ALL_SPRITES = 0xF000;     // CLXCON : the odd sprites too
   const unsigned int NO_PLAYFIELD = 0x00C3;    // Planes 1 and 2 must be 1 : never where they are empty

   // The same line of 320 pixels everywhere, up to 6 planes, and 8 sprites of one line
   class CollisionRig : public DisplayRig
   {
   public:
      // The planes are empty, unless Plane() fills them
      explicit CollisionRig(unsigned short bplcon0 = 0x1200)
      {
         GoTo(10);
         const bool hires = (bplcon0 & 0x8000) != 0;
         const unsigned short modulo = hires ? static_cast<unsigned short>(-80) : static_cast<unsigned short>(-40);
         Reg(0x8E, 0x2C81);
         Reg(0x90, 0x2CC1);
         Reg(0x92, hires ? 0x3C : 0x38);
         Reg(0x94, hires ? 0xD4 : 0xD0);
         Reg(0x100, bplcon0);
         Reg(0x102, 0);
         Reg(0x104, 0x24);
         Reg(0x108, modulo);
         Reg(0x10A, modulo);
         for (unsigned int i = 0; i < 6; i++)
         {
            const unsigned int address = PLANES + i * 0x100;
            Reg(0xE0 + i * 4, address >> 16);
            Reg(0xE2 + i * 4, address & 0xFFFF);
         }
         for (int i = 0; i < 8; i++)
            Hide(i);
         Reg(0x96, 0x8320);         // DMAEN | BPLEN | SPREN
      }

      // Word of a plane (1-6)
      void Plane(unsigned int plane, unsigned int word, unsigned short data) { Word(PLANES + (plane - 1) * 0x100 + word * 2, data); }

      // hstart $81 : first pixel of the planes
      void Show(int sprite, unsigned short hstart, unsigned short line, unsigned short data = 0xFFFF, unsigned short datb = 0)
      {
         Sprite(SPRITE + sprite * 0x20, hstart, line, line + 1, { { data, datb } });
         SpritePointer(sprite, SPRITE + sprite * 0x20);
      }
      void Hide(int sprite)
      {
         Word(SPRITE + sprite * 0x20, 0);
         Word(SPRITE + sprite * 0x20 + 2, 0);
         SpritePointer(sprite, SPRITE + sprite * 0x20);
      }

      // Collisions of one frame, without the bit 15
      unsigned int Collisions(unsigned int clxcon)
      {
         GoTo(20);
         Reg(0x98, static_cast<unsigned short>(clxcon));
         Read();
         Frame();
         return Read() & 0x7FFF;
      }
      unsigned int Read() { return Engine().GetMotherboard()->GetDenise()->ReadClxDat(); }
   };
}

// One bit for each couple of pairs
TEST(Collisions, SpriteToSprite)
{
   const unsigned int expected[4][4] = {
      { 0, 0x0200, 0x0400, 0x0800 },
      { 0, 0, 0x1000, 0x2000 },
      { 0, 0, 0, 0x4000 } };
   for (int a = 0; a < 4; a++)
   {
      for (int b = a + 1; b < 4; b++)
      {
         CollisionRig rig;
         rig.Show(a * 2, 0xA0, 0x60);
         rig.Show(b * 2, 0xAF, 0x60);        // One pixel in common
         EXPECT_EQ(rig.Collisions(NO_PLAYFIELD), expected[a][b]) << a << " " << b;
         rig.Show(b * 2, 0xB0, 0x60);        // Side by side
         EXPECT_EQ(rig.Collisions(NO_PLAYFIELD), 0u) << a << " " << b;
         rig.Show(b * 2, 0xA0, 0x61);        // One above the other
         EXPECT_EQ(rig.Collisions(NO_PLAYFIELD), 0u) << a << " " << b;
      }
   }
}

// The shapes collide, not the rectangles. DATB counts like DATA
TEST(Collisions, TransparentPixels)
{
   CollisionRig rig;
   rig.Show(0, 0xA0, 0x60, 0xF0F0);
   rig.Show(2, 0xA0, 0x60, 0x0F0F);
   EXPECT_EQ(rig.Collisions(NO_PLAYFIELD), 0u);
   rig.Show(2, 0xA0, 0x60, 0x0F0F, 0x0010);
   EXPECT_EQ(rig.Collisions(NO_PLAYFIELD), 0x0200u);
}

// ENSP1-7 : the odd sprites only if asked, and never against the other one of the pair
TEST(Collisions, OddSprites)
{
   for (int pair = 0; pair < 4; pair++)
   {
      const int other = pair == 0 ? 1 : 0;
      const unsigned int expected = pair == 0 ? 0x0200 : 0x0100 << pair;
      CollisionRig rig;
      rig.Show(pair * 2 + 1, 0xA0, 0x60);
      rig.Show(other * 2, 0xA0, 0x60);
      EXPECT_EQ(rig.Collisions(NO_PLAYFIELD), 0u) << pair;
      EXPECT_EQ(rig.Collisions(NO_PLAYFIELD | (ALL_SPRITES & ~(0x1000u << pair))), 0u) << pair;
      EXPECT_EQ(rig.Collisions(NO_PLAYFIELD | (0x1000u << pair)), expected) << pair;
   }

   CollisionRig rig;
   rig.Show(0, 0xA0, 0x60);
   rig.Show(1, 0xA0, 0x60);
   EXPECT_EQ(rig.Collisions(NO_PLAYFIELD | ALL_SPRITES), 0u);
}

// Dual playfield : odd planes in bits 1-4, even planes in bits 5-8
TEST(Collisions, SpriteToPlayfield)
{
   for (int pair = 0; pair < 4; pair++)
   {
      CollisionRig rig(0x2600);
      rig.Plane(1, 2, 0x8000);               // Pixel 32
      rig.Plane(2, 4, 0x8000);               // Pixel 64
      rig.Show(pair * 2, 0x81 + 32, 0x60);
      EXPECT_EQ(rig.Collisions(0x00C3), 0x0002u << pair) << pair;
      rig.Show(pair * 2, 0x81 + 64, 0x60);
      EXPECT_EQ(rig.Collisions(0x00C3), 0x0020u << pair) << pair;
      rig.Show(pair * 2, 0x81 + 33, 0x60);   // Between the two
      EXPECT_EQ(rig.Collisions(0x00C3), 0u) << pair;
      rig.Show(pair * 2, 0x81 + 17, 0x60);   // Last pixel of the sprite
      EXPECT_EQ(rig.Collisions(0x00C3), 0x0002u << pair) << pair;
   }
}

// Behind the playfield, a sprite not shown collides
TEST(Collisions, WhateverThePriority)
{
   CollisionRig rig;
   rig.Plane(1, 2, 0xFFFF);
   rig.Show(0, 0x81 + 32, 0x60);
   rig.Reg(0x104, 0);
   EXPECT_EQ(rig.Collisions(0x0041) & 0x0002, 0x0002u);
}

// Single playfield : without a match of the even planes, no collision with the odd ones either
TEST(Collisions, SinglePlayfield)
{
   CollisionRig rig(0x2200);
   rig.Plane(1, 2, 0x8000);
   rig.Show(0, 0x81 + 32, 0x60);
   EXPECT_EQ(rig.Collisions(0x00C3), 0u);          // Color 3 : there is only the color 1
   EXPECT_EQ(rig.Collisions(0x00C1), 0x0023u);     // Color 1
   rig.Reg(0x100, 0x2600);
   EXPECT_EQ(rig.Collisions(0x00C3), 0x0002u);     // Dual playfield : each one alone
}

// Bit 0 : one pixel where the two playfields match
TEST(Collisions, PlayfieldToPlayfield)
{
   CollisionRig rig(0x6600);
   rig.Plane(5, 3, 0x0100);
   rig.Plane(6, 3, 0x0080);
   EXPECT_EQ(rig.Collisions(0x0C30), 0u);
   rig.Plane(6, 3, 0x0100);
   EXPECT_EQ(rig.Collisions(0x0C30), 0x0001u);
   // The planes not enabled are ignored, whatever the value asked
   EXPECT_EQ(rig.Collisions(0x0C3F), 0x0001u);
   // The other planes must be 0, and they are
   EXPECT_EQ(rig.Collisions(0x0FF0), 0x0001u);
   rig.Plane(1, 3, 0x0100);
   EXPECT_EQ(rig.Collisions(0x0FF0), 0u);
}

// No plane enabled : always a match, for every sprite displayed
TEST(Collisions, NoPlaneEnabled)
{
   CollisionRig rig;
   EXPECT_EQ(rig.Collisions(0), 0x0001u);
   rig.Show(4, 0xA0, 0x60);
   EXPECT_EQ(rig.Collisions(0), 0x0001u | 0x0008u | 0x0080u);
}

// Nothing collides out of the display window
TEST(Collisions, DisplayWindow)
{
   CollisionRig rig;
   rig.Show(0, 0x70, 0x60);
   rig.Show(2, 0x70, 0x60);
   EXPECT_EQ(rig.Collisions(NO_PLAYFIELD), 0u);          // Pixels $70 to $7F, the window starts at $81
   rig.Show(0, 0x72, 0x60);
   rig.Show(2, 0x72, 0x60);
   EXPECT_EQ(rig.Collisions(NO_PLAYFIELD), 0x0200u);     // Up to $81
   rig.Show(0, 0xA0, 0x2B);
   rig.Show(2, 0xA0, 0x2B);
   EXPECT_EQ(rig.Collisions(NO_PLAYFIELD), 0u);          // The line before the window
   rig.Show(0, 0xA0, 0x2C);
   rig.Show(2, 0xA0, 0x2C);
   EXPECT_EQ(rig.Collisions(NO_PLAYFIELD), 0x0200u);
}

// High resolution : only the first of the two pixels is seen
TEST(Collisions, HighResolution)
{
   CollisionRig rig(0x9200);
   rig.Show(0, 0x81, 0x60);
   for (unsigned int word = 0; word < 40; word++)
      rig.Plane(1, word, 0xAAAA);
   EXPECT_EQ(rig.Collisions(0x0041) & 0x0002, 0x0002u);
   for (unsigned int word = 0; word < 40; word++)
      rig.Plane(1, word, 0x5555);
   EXPECT_EQ(rig.Collisions(0x0041) & 0x0002, 0u);
}

// Read by the 68000 : the collisions stay until the read, which clears them
TEST(Collisions, ReadAndClear)
{
   CollisionRig rig;
   rig.Show(0, 0xA0, 0x60);
   rig.Show(2, 0xA0, 0x60);
   rig.GoTo(20);
   rig.Reg(0x98, NO_PLAYFIELD);
   rig.Read();
   rig.Frame();
   const unsigned char program[] = {
      0x30, 0x39, 0x00, 0xDF, 0xF0, 0x0E,       // MOVE.W $DFF00E,D0
      0x32, 0x39, 0x00, 0xDF, 0xF0, 0x0E,       // MOVE.W $DFF00E,D1
      0x60, 0xFE };                             // BRA.S *
   rig.Engine().RunOpcode(program, sizeof(program), 3);
   EXPECT_EQ(rig.Engine().Get68k()->GetDataRegister(0) & 0xFFFF, 0x8200u);
   EXPECT_EQ(rig.Engine().Get68k()->GetDataRegister(1) & 0xFFFF, 0x8000u);
}

// Snapshots : kept, and not expected from the files made before
TEST(Collisions, Snapshot)
{
   CollisionRig rig;
   rig.Show(0, 0xA0, 0x60);
   rig.Show(2, 0xA0, 0x60);
   rig.GoTo(20);
   rig.Reg(0x98, NO_PLAYFIELD);
   rig.Read();
   rig.Frame();
   StateArchive saved;
   Denise* denise = rig.Engine().GetMotherboard()->GetDenise();
   denise->SyncState(saved);

   rig.Read();
   StateArchive same(saved.GetData(), StateArchive::VERSION);
   denise->SyncState(same);
   EXPECT_TRUE(same.IsOk() && same.IsEnd());
   EXPECT_EQ(rig.Read(), 0x8200u);

   std::vector<unsigned char> old = saved.GetData();
   old.resize(old.size() - 2 * 8);              // Version 2 : without CLXCON and CLXDAT
   StateArchive before(old, 2);
   denise->SyncState(before);
   EXPECT_TRUE(before.IsOk() && before.IsEnd());
   EXPECT_EQ(rig.Read(), 0x8000u);
}
