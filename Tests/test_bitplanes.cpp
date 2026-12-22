// Bitplane DMA : number of words read on each line (DDFSTRT / DDFSTOP), and modulos.

#include <cstring>

#include "gtest/gtest.h"
#include "TestEngineCpu.h"

namespace
{
   const unsigned int PLANES = 0x20000;

   class BitplaneRig
   {
   public:
      BitplaneRig()
      {
         memset(engine_.GetRam(), 0, 512 * 1024);
         const unsigned char loop[] = { 0x60, 0xFE };     // BRA.S * : keep the CPU quiet
         engine_.RunOpcode(loop, sizeof(loop), 1);
      }

      void Reg(unsigned int address, unsigned short data) { engine_.GetBus()->SetRGA(address, data); }
      unsigned int Pointer(int plane) { return engine_.GetMotherboard()->GetBitplanes()->bplxpt_[plane]; }

      void GoTo(unsigned int line)
      {
         Agnus* agnus = engine_.GetMotherboard()->GetAgnus();
         do { engine_.GetMotherboard()->Tick(); } while (agnus->GetVerticalPos() != line || agnus->GetHorizontalPos() != 40);
      }

      // Screen of 200 lines, pointers set during the vertical blanking
      void Screen(unsigned short bplcon0, unsigned short ddfstrt, unsigned short ddfstop, short mod1, short mod2)
      {
         GoTo(10);
         Reg(0x8E, 0x2C81);
         Reg(0x90, 0xF4C1);
         Reg(0x92, ddfstrt);
         Reg(0x94, ddfstop);
         Reg(0x100, bplcon0);
         Reg(0x108, mod1);
         Reg(0x10A, mod2);
         for (int i = 0; i < 6; i++)
         {
            Reg(0xE0 + i * 4, PLANES >> 16);
            Reg(0xE2 + i * 4, PLANES & 0xFFFF);
         }
         Reg(0x96, 0x8300);      // DMAEN | BPLEN
      }

   private:
      TestEngineCpu engine_;
   };
}

TEST(Bitplanes, WordsPerLine)
{
   const struct { unsigned short con0, ddfstrt, ddfstop; int planes, bytes; } cases[] =
   {
      { 0x5200, 0x38, 0xD0, 5, 40 },    // 320 pixels
      { 0x6200, 0x38, 0xD0, 6, 40 },
      { 0x1200, 0x30, 0xD0, 1, 42 },    // One more word for the scrolling
      { 0x2200, 0x30, 0xD8, 2, 44 },    // Overscan
      { 0x3200, 0x40, 0xC8, 3, 36 },
      { 0xC200, 0x3C, 0xD4, 4, 80 },    // 640 pixels
      { 0x9200, 0x3C, 0xD4, 1, 80 },
      { 0xA200, 0x3C, 0xD0, 2, 80 },    // DDFSTOP within a unit : the next one is the last
      { 0xC200, 0x44, 0xCC, 4, 72 },
   };
   BitplaneRig rig;
   for (const auto& c : cases)
   {
      rig.Screen(c.con0, c.ddfstrt, c.ddfstop, 0, 0);
      rig.GoTo(100);
      unsigned int before[6];
      for (int i = 0; i < c.planes; i++) before[i] = rig.Pointer(i);
      rig.GoTo(101);
      for (int i = 0; i < c.planes; i++)
      {
         EXPECT_EQ((int)(rig.Pointer(i) - before[i]), c.bytes)
            << std::hex << "con0 " << c.con0 << " ddf " << c.ddfstrt << "-" << c.ddfstop << " plane " << i;
      }
   }
}

// The modulo is added after the lines really read, and only after them
TEST(Bitplanes, Modulo)
{
   BitplaneRig rig;
   rig.Screen(0x2200, 0x38, 0xD0, 80, -40);
   rig.GoTo(30);
   EXPECT_EQ(rig.Pointer(0), PLANES);
   EXPECT_EQ(rig.Pointer(1), PLANES);
   rig.GoTo(300);
   EXPECT_EQ(rig.Pointer(0), PLANES + 200 * 120);
   EXPECT_EQ(rig.Pointer(1), PLANES);

   // DMA off : pointers do not move
   rig.Reg(0x96, 0x0100);
   rig.GoTo(299);
   EXPECT_EQ(rig.Pointer(0), PLANES + 200 * 120);
}
