// Blitter : data path (shift, minterms, fill), area blits, zero flag, DMA control, line mode.
//
// Expected values come from the Hardware Reference Manual (chapter 6) or are computed by hand
// (see comments). Line mode is checked against an independent Bresenham implementation that
// follows the HRM register setup.

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <set>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "TestEngineCpu.h"

namespace
{
   enum Reg : unsigned short
   {
      BLTCON0 = 0x40, BLTCON1 = 0x42, BLTAFWM = 0x44, BLTALWM = 0x46,
      BLTCPTH = 0x48, BLTCPTL = 0x4A, BLTBPTH = 0x4C, BLTBPTL = 0x4E,
      BLTAPTH = 0x50, BLTAPTL = 0x52, BLTDPTH = 0x54, BLTDPTL = 0x56,
      BLTSIZE = 0x58,
      BLTCMOD = 0x60, BLTBMOD = 0x62, BLTAMOD = 0x64, BLTDMOD = 0x66,
      BLTCDAT = 0x70, BLTBDAT = 0x72, BLTADAT = 0x74,
      DMACON = 0x96,
   };

   const unsigned short DMAF_BZERO = 0x2000;
   const unsigned short DMAF_BBUSY = 0x4000;

   class BlitterRig
   {
   public:
      BlitterRig()
      {
         memset(engine_.GetRam(), 0, 512 * 1024);
         const unsigned char loop[] = { 0x60, 0xFE };     // BRA.S *
         engine_.RunOpcode(loop, sizeof(loop), 1);
         Write(DMACON, 0x7FFF);
      }

      Motherboard* Mb() { return engine_.GetMotherboard(); }
      Blitter* Blt() { return Mb()->GetAgnus()->GetBlitter(); }
      unsigned short Dmaconr() { return Mb()->GetDmaControl()->dmacon_; }

      void Write(unsigned short reg, unsigned short value) { Mb()->GetBus()->SetRGA(reg, value); }
      void WritePtr(unsigned short reg_h, unsigned int address)
      {
         Write(reg_h, address >> 16);
         Write(reg_h + 2, address & 0xFFFF);
      }

      void Poke(unsigned int address, const std::vector<unsigned short>& words)
      {
         unsigned char* ram = engine_.GetRam();
         for (size_t i = 0; i < words.size(); i++)
         {
            ram[address + i * 2] = words[i] >> 8;
            ram[address + i * 2 + 1] = words[i] & 0xFF;
         }
      }
      unsigned short Peek(unsigned int address)
      {
         unsigned char* ram = engine_.GetRam();
         return (ram[address] << 8) | ram[address + 1];
      }

      void EnableBlitterDma() { Write(DMACON, 0x8240); }

      // Run until the blit is done. Returns the number of color clocks used (or 0 if not done).
      unsigned int Run(unsigned int max_ticks = 200000)
      {
         for (unsigned int i = 1; i <= max_ticks; i++)
         {
            Mb()->Tick();
            if (!Blt()->IsBusy())
               return i;
         }
         return 0;
      }

      TestEngineCpu engine_;
   };
}

////////////////////////////////////////////////////////////////////////////
// Data path

TEST(Blitter, Shift)
{
   // Ascending : right shift, bits from the previous word
   EXPECT_EQ(Blitter::Shift(false, 0, 0xFFFF, 0x1234), 0x1234);
   EXPECT_EQ(Blitter::Shift(false, 4, 0xABCD, 0x1234), 0xD123);
   EXPECT_EQ(Blitter::Shift(false, 15, 0x0001, 0x8000), 0x0003);
   // Descending : left shift, bits from the previous (right hand) word
   EXPECT_EQ(Blitter::Shift(true, 0, 0xFFFF, 0x1234), 0x1234);
   EXPECT_EQ(Blitter::Shift(true, 4, 0xABCD, 0x1234), 0x234A);
   EXPECT_EQ(Blitter::Shift(true, 15, 0x8000, 0x0001), 0xC000);
}

TEST(Blitter, MinTerm)
{
   const unsigned short a = 0xFF00, b = 0xF0F0, c = 0xCCCC;
   EXPECT_EQ(Blitter::MinTerm(0xF0, a, b, c), a);                   // D = A
   EXPECT_EQ(Blitter::MinTerm(0xCC, a, b, c), b);                   // D = B
   EXPECT_EQ(Blitter::MinTerm(0xAA, a, b, c), c);                   // D = C
   EXPECT_EQ(Blitter::MinTerm(0xCA, a, b, c), (a & b) | (~a & c) & 0xFFFF);   // cookie cut
   EXPECT_EQ(Blitter::MinTerm(0x5A, a, b, c), (a ^ c) & 0xFFFF);    // A xor C
   EXPECT_EQ(Blitter::MinTerm(0x00, a, b, c), 0);
   EXPECT_EQ(Blitter::MinTerm(0xFF, a, b, c), 0xFFFF);
}

// HRM "Area Fill Mode" examples : 00100100-00011000
TEST(Blitter, Fill_HRM_examples)
{
   bool carry = false;
   EXPECT_EQ(Blitter::Fill(true, carry, 0x2418), 0x3C18);    // inclusive : 00111100-00011000
   carry = false;
   EXPECT_EQ(Blitter::Fill(false, carry, 0x2418), 0x1C08);   // exclusive : 00011100-00001000
   carry = true;
   EXPECT_EQ(Blitter::Fill(true, carry, 0x2418), 0xE7FF);    // FCI, inclusive : 11100111-11111111
   carry = true;
   EXPECT_EQ(Blitter::Fill(false, carry, 0x2418), 0xE3F7);   // FCI, exclusive : 11100011-11110111
}

////////////////////////////////////////////////////////////////////////////
// Area mode

// A -> D, ascending, shift 4, last word mask $FF00.
// The "old" A word used by the shifter is the masked one, and it carries to the next line.
TEST(Blitter, Copy_ascending_shift_masks)
{
   BlitterRig rig;
   rig.Poke(0x2000, { 0x1234, 0x5678, 0x9ABC, 0xDEF0 });
   rig.WritePtr(BLTAPTH, 0x2000);
   rig.WritePtr(BLTDPTH, 0x3000);
   rig.Write(BLTAMOD, 0);
   rig.Write(BLTDMOD, 2);
   rig.Write(BLTAFWM, 0xFFFF);
   rig.Write(BLTALWM, 0xFF00);
   rig.Write(BLTCON0, 0x49F0);       // ASH=4, A+D, D=A
   rig.Write(BLTCON1, 0x0000);
   rig.EnableBlitterDma();
   rig.Write(BLTSIZE, (2 << 6) | 2);
   ASSERT_NE(rig.Run(), 0u);

   // masked : 1234 5600 / 9ABC DE00
   EXPECT_EQ(rig.Peek(0x3000), 0x0123);     // (0000 1234) >> 4
   EXPECT_EQ(rig.Peek(0x3002), 0x4560);     // (1234 5600) >> 4
   EXPECT_EQ(rig.Peek(0x3006), 0x09AB);     // (5600 9ABC) >> 4 : masked old word
   EXPECT_EQ(rig.Peek(0x3008), 0xCDE0);     // (9ABC DE00) >> 4
   EXPECT_EQ(rig.Peek(0x3004), 0x0000);     // modulo : untouched

   // Pointers after the blit : past the last word + modulo
   EXPECT_EQ(rig.Blt()->GetPointer(0), 0x2008u);
   EXPECT_EQ(rig.Blt()->GetPointer(3), 0x300Cu);
   EXPECT_EQ(rig.Dmaconr() & DMAF_BBUSY, 0);
   EXPECT_EQ(rig.Mb()->GetPaula()->GetIntReqR() & 0x0040, 0x0040);   // BLIT interrupt request
}

// Same image, descending (pointers on the last word) : the whole image moves 4 pixels left
TEST(Blitter, Copy_descending_shift)
{
   BlitterRig rig;
   rig.Poke(0x2000, { 0x1234, 0x5678, 0x9ABC, 0xDEF0 });
   rig.WritePtr(BLTAPTH, 0x2006);
   rig.WritePtr(BLTDPTH, 0x3008);
   rig.Write(BLTAMOD, 0);
   rig.Write(BLTDMOD, 2);
   rig.Write(BLTAFWM, 0xFFFF);
   rig.Write(BLTALWM, 0xFFFF);
   rig.Write(BLTCON0, 0x49F0);
   rig.Write(BLTCON1, 0x0002);       // DESC
   rig.EnableBlitterDma();
   rig.Write(BLTSIZE, (2 << 6) | 2);
   ASSERT_NE(rig.Run(), 0u);

   EXPECT_EQ(rig.Peek(0x3000), 0x2345);
   EXPECT_EQ(rig.Peek(0x3002), 0x6789);
   EXPECT_EQ(rig.Peek(0x3006), 0xABCD);
   EXPECT_EQ(rig.Peek(0x3008), 0xEF00);
}

// Cookie cut D = AB + /AC with A disabled (constant from BLTADAT)
TEST(Blitter, Cookie_cut_A_constant)
{
   BlitterRig rig;
   rig.Poke(0x2000, { 0x1234 });     // B
   rig.Poke(0x3000, { 0xABCD });     // C = D
   rig.WritePtr(BLTBPTH, 0x2000);
   rig.WritePtr(BLTCPTH, 0x3000);
   rig.WritePtr(BLTDPTH, 0x3000);
   rig.Write(BLTAFWM, 0xFFFF);
   rig.Write(BLTALWM, 0xFFFF);
   rig.Write(BLTADAT, 0xFF00);
   rig.Write(BLTCON0, 0x07CA);       // B+C+D
   rig.Write(BLTCON1, 0x0000);
   rig.EnableBlitterDma();
   rig.Write(BLTSIZE, (1 << 6) | 1);
   ASSERT_NE(rig.Run(), 0u);
   EXPECT_EQ(rig.Peek(0x3000), 0x12CD);
}

// Fill, descending, 2 lines of 2 words. The carry goes from word to word, and is reset to FCI
// at the start of every line.
TEST(Blitter, Fill_blit)
{
   for (int exclusive = 0; exclusive < 2; exclusive++)
   {
      BlitterRig rig;
      rig.Poke(0x2000, { 0x0010, 0x0800, 0x0010, 0x0800 });
      rig.WritePtr(BLTAPTH, 0x2006);
      rig.WritePtr(BLTDPTH, 0x3006);
      rig.Write(BLTAMOD, 0);
      rig.Write(BLTDMOD, 0);
      rig.Write(BLTAFWM, 0xFFFF);
      rig.Write(BLTALWM, 0xFFFF);
      rig.Write(BLTCON0, 0x09F0);
      rig.Write(BLTCON1, exclusive ? 0x0012 : 0x000A);
      rig.EnableBlitterDma();
      rig.Write(BLTSIZE, (2 << 6) | 2);
      ASSERT_NE(rig.Run(), 0u);
      for (unsigned int line = 0; line < 2; line++)
      {
         EXPECT_EQ(rig.Peek(0x3000 + line * 4), exclusive ? 0x000F : 0x001F) << "line " << line;
         EXPECT_EQ(rig.Peek(0x3002 + line * 4), 0xF800) << "line " << line;
      }
   }
}

// Zero flag : collision detection with D disabled (memory not written)
TEST(Blitter, Zero_flag)
{
   BlitterRig rig;
   rig.Poke(0x2000, { 0xF0F0, 0x0F0F, 0x0F1F });
   rig.Poke(0x3000, { 0x5555 });
   rig.WritePtr(BLTAPTH, 0x2000);
   rig.WritePtr(BLTBPTH, 0x2002);
   rig.WritePtr(BLTDPTH, 0x3000);
   rig.Write(BLTAFWM, 0xFFFF);
   rig.Write(BLTALWM, 0xFFFF);
   rig.Write(BLTCON0, 0x0CC0);       // A+B, D = AB, no D
   rig.Write(BLTCON1, 0x0000);
   rig.EnableBlitterDma();
   rig.Write(BLTSIZE, (1 << 6) | 1);
   ASSERT_NE(rig.Run(), 0u);
   EXPECT_EQ(rig.Dmaconr() & DMAF_BZERO, DMAF_BZERO);
   EXPECT_EQ(rig.Peek(0x3000), 0x5555);

   rig.WritePtr(BLTAPTH, 0x2000);
   rig.WritePtr(BLTBPTH, 0x2004);    // overlaps on bit 4
   rig.Write(BLTSIZE, (1 << 6) | 1);
   ASSERT_NE(rig.Run(), 0u);
   EXPECT_EQ(rig.Dmaconr() & DMAF_BZERO, 0);
   EXPECT_EQ(rig.Peek(0x3000), 0x5555);
}

// BLTSIZE written while blitter DMA is off : BBUSY set, the blit waits.
// Clearing other DMACON bits must not clear BBUSY.
TEST(Blitter, DMA_control)
{
   BlitterRig rig;
   rig.Poke(0x2000, { 0x1234 });
   rig.WritePtr(BLTAPTH, 0x2000);
   rig.WritePtr(BLTDPTH, 0x3000);
   rig.Write(BLTAFWM, 0xFFFF);
   rig.Write(BLTALWM, 0xFFFF);
   rig.Write(BLTCON0, 0x09F0);
   rig.Write(BLTCON1, 0x0000);
   rig.Write(BLTSIZE, (1 << 6) | 1);
   for (int i = 0; i < 1000; i++)
      rig.Mb()->Tick();
   EXPECT_EQ(rig.Dmaconr() & DMAF_BBUSY, DMAF_BBUSY);
   EXPECT_EQ(rig.Peek(0x3000), 0);

   rig.Write(DMACON, 0x0010);        // clear DSKEN : BBUSY stays
   EXPECT_EQ(rig.Dmaconr() & DMAF_BBUSY, DMAF_BBUSY);

   rig.EnableBlitterDma();
   ASSERT_NE(rig.Run(), 0u);
   EXPECT_EQ(rig.Peek(0x3000), 0x1234);
   EXPECT_EQ(rig.Dmaconr() & DMAF_BBUSY, 0);
}

// Cycles per word (HRM "Blitter Speed") : A+D = 2 memory cycles, A+B+D = 3. The blitter can
// use any free color clock. With BLTPRI ("nasty") the CPU never gets a slot during the blit;
// without it, a waiting CPU gets 1 slot in 4.
TEST(Blitter, Cycles_per_word)
{
   unsigned int ticks[2][2];
   for (int nasty = 0; nasty < 2; nasty++)
   {
      for (int with_b = 0; with_b < 2; with_b++)
      {
         BlitterRig rig;
         rig.WritePtr(BLTAPTH, 0x2000);
         rig.WritePtr(BLTBPTH, 0x4000);
         rig.WritePtr(BLTDPTH, 0x3000);
         rig.Write(BLTCON0, with_b ? 0x0DF0 : 0x09F0);
         rig.Write(BLTCON1, 0x0000);
         rig.Write(DMACON, nasty ? 0x8640 : 0x8240);
         rig.Write(BLTSIZE, (16 << 6) | 16);     // 256 words
         ticks[nasty][with_b] = rig.Run();
         ASSERT_NE(ticks[nasty][with_b], 0u);
      }
   }
   // Nasty : only refresh slots (4 per line) are lost
   EXPECT_NEAR(ticks[1][0], 256 * 2, 256 * 2 / 10);
   EXPECT_NEAR(ticks[1][1], 256 * 3, 256 * 3 / 10);
   // Not nasty : the CPU (BRA.S loop) steals slots
   EXPECT_GT(ticks[0][0], ticks[1][0] + 256 * 2 / 10);
   EXPECT_LT(ticks[0][0], 256 * 2 * 4 / 3 + 256 * 2 / 10);
}

////////////////////////////////////////////////////////////////////////////
// Line mode

namespace
{
   const unsigned int PLANE = 0x10000;
   const unsigned int ROW_BYTES = 8;      // 64 pixels wide

   // Octant code (BLTCON1 bits 4-2) from the direction : HRM table 6-3
   unsigned short OctantCode(int x1, int y1, int x2, int y2)
   {
      const int dx = abs(x2 - x1), dy = abs(y2 - y1);
      const bool x_major = dx >= dy;
      const bool x_neg = x2 < x1, y_neg = y2 < y1;
      // SUD : X major. SUL : the minor axis goes up/left. AUL : the major axis goes up/left.
      unsigned short code = 0;
      if (x_major)  code = 0x4 | (y_neg ? 0x2 : 0) | (x_neg ? 0x1 : 0);
      else          code = (x_neg ? 0x2 : 0) | (y_neg ? 0x1 : 0);
      return code;
   }

   std::set<std::pair<int, int>> Bresenham(int x1, int y1, int x2, int y2, bool one_dot)
   {
      std::set<std::pair<int, int>> pixels;
      int dx = abs(x2 - x1), dy = abs(y2 - y1);
      const bool x_major = dx >= dy;
      const int ldelta = x_major ? dx : dy, sdelta = x_major ? dy : dx;
      const int sx = x2 < x1 ? -1 : 1, sy = y2 < y1 ? -1 : 1;
      int err = 4 * sdelta - 2 * ldelta;
      int x = x1, y = y1, last_row = -1;
      for (int i = 0; i <= ldelta; i++)
      {
         if (!one_dot || y != last_row)
            pixels.insert({ x, y });
         last_row = y;
         if (err >= 0)
         {
            if (x_major) y += sy; else x += sx;
            err += 4 * (sdelta - ldelta);
         }
         else
         {
            err += 4 * sdelta;
         }
         if (x_major) x += sx; else y += sy;
      }
      return pixels;
   }

   void DrawLine(BlitterRig& rig, int x1, int y1, int x2, int y2, bool one_dot)
   {
      const int dx = std::max(abs(x2 - x1), abs(y2 - y1));
      const int dy = std::min(abs(x2 - x1), abs(y2 - y1));
      const int acc = 4 * dy - 2 * dx;
      const unsigned int start = PLANE + y1 * ROW_BYTES + (x1 >> 4) * 2;

      rig.Write(BLTADAT, 0x8000);
      rig.Write(BLTBDAT, 0xFFFF);
      rig.Write(BLTAFWM, 0xFFFF);
      rig.Write(BLTALWM, 0xFFFF);
      rig.Write(BLTAMOD, static_cast<unsigned short>(4 * (dy - dx)));
      rig.Write(BLTBMOD, static_cast<unsigned short>(4 * dy));
      rig.Write(BLTCMOD, ROW_BYTES);
      rig.Write(BLTDMOD, ROW_BYTES);
      rig.WritePtr(BLTAPTH, static_cast<unsigned short>(acc) & 0xFFFF);
      rig.WritePtr(BLTCPTH, start);
      rig.WritePtr(BLTDPTH, start);
      rig.Write(BLTCON0, static_cast<unsigned short>(((x1 & 0xF) << 12) | 0x0BCA));   // A+C+D, AB+/AC
      rig.Write(BLTCON1, static_cast<unsigned short>((OctantCode(x1, y1, x2, y2) << 2) | (acc < 0 ? 0x40 : 0) | (one_dot ? 0x2 : 0) | 0x1));
      rig.EnableBlitterDma();
      rig.Write(BLTSIZE, static_cast<unsigned short>(((dx + 1) << 6) | 2));
   }

   std::set<std::pair<int, int>> ReadPlane(BlitterRig& rig, int rows)
   {
      std::set<std::pair<int, int>> pixels;
      for (int y = 0; y < rows; y++)
         for (int x = 0; x < static_cast<int>(ROW_BYTES * 8); x++)
            if (rig.Peek(PLANE + y * ROW_BYTES + (x >> 4) * 2) & (0x8000 >> (x & 0xF)))
               pixels.insert({ x, y });
      return pixels;
   }

   void CheckLine(int x1, int y1, int x2, int y2, bool one_dot = false)
   {
      BlitterRig rig;
      DrawLine(rig, x1, y1, x2, y2, one_dot);
      ASSERT_NE(rig.Run(), 0u);
      EXPECT_EQ(ReadPlane(rig, 64), Bresenham(x1, y1, x2, y2, one_dot))
         << "line (" << x1 << "," << y1 << ") - (" << x2 << "," << y2 << ")" << (one_dot ? " one dot" : "");
   }
}

TEST(Blitter, Line_octants)
{
   // One line per octant, from the centre of the plane, crossing word boundaries
   const int cx = 30, cy = 30;
   CheckLine(cx, cy, cx + 21, cy + 7);
   CheckLine(cx, cy, cx + 7, cy + 21);
   CheckLine(cx, cy, cx - 7, cy + 21);
   CheckLine(cx, cy, cx - 21, cy + 7);
   CheckLine(cx, cy, cx - 21, cy - 7);
   CheckLine(cx, cy, cx - 7, cy - 21);
   CheckLine(cx, cy, cx + 7, cy - 21);
   CheckLine(cx, cy, cx + 21, cy - 7);
   // Horizontal, vertical, diagonal
   CheckLine(2, 5, 40, 5);
   CheckLine(17, 3, 17, 40);
   CheckLine(10, 10, 40, 40);
}

TEST(Blitter, Line_one_dot)
{
   CheckLine(3, 4, 50, 12, true);
   CheckLine(50, 40, 3, 30, true);
}
