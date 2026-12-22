// Copper : WAIT / SKIP comparisons, register protection, cadence.
//
// The Copper list makes MOVEs to INTREQ (always allowed) : the beam position at which the
// request bit appears tells when the MOVE was executed. No bitplane/sprite DMA is running.

#include <cstring>
#include <vector>

#include "gtest/gtest.h"
#include "TestEngineCpu.h"

namespace
{
   const unsigned short INTREQ = 0x9C;
   const unsigned short SET_COPER = 0x8010;
   const unsigned short SET_SOFT = 0x8004;
   const unsigned int COPPER_LIST = 0x1000;
   const unsigned int CCK_PER_FRAME = 227 * 312;

   struct BeamPos
   {
      int v = -1;
      int h = -1;
      bool Found() const { return v >= 0; }
   };

   class CopperRig
   {
   public:
      CopperRig()
      {
         memset(engine_.GetRam(), 0, 512 * 1024);
         const unsigned char loop[] = { 0x60, 0xFE };     // BRA.S * : keep the CPU quiet
         engine_.RunOpcode(loop, sizeof(loop), 1);
      }

      Motherboard* Mb() { return engine_.GetMotherboard(); }

      void Load(const std::vector<unsigned short>& list)
      {
         unsigned char* ram = engine_.GetRam();
         for (size_t i = 0; i < list.size(); i++)
         {
            ram[COPPER_LIST + i * 2] = list[i] >> 8;
            ram[COPPER_LIST + i * 2 + 1] = list[i] & 0xFF;
         }
      }

      // Wait for the start of a frame, then start the Copper with COPJMP1
      void Start()
      {
         Agnus* agnus = Mb()->GetAgnus();
         for (unsigned int i = 0; i < 2 * CCK_PER_FRAME; i++)
         {
            Mb()->Tick();
            if (agnus->GetVerticalPos() == 1 && agnus->GetHorizontalPos() == 0)
               break;
         }
         Bus* bus = Mb()->GetBus();
         bus->SetRGA(0x80, COPPER_LIST >> 16);
         bus->SetRGA(0x82, COPPER_LIST & 0xFFFF);
         bus->SetRGA(0x96, 0x8280);   // DMAEN | COPEN
         bus->SetRGA(0x88, 0);        // COPJMP1
      }

      // Run until the INTREQ bit appears (or the frame ends) and return the beam position
      BeamPos RunUntil(unsigned short intreq_bit)
      {
         BeamPos pos;
         Agnus* agnus = Mb()->GetAgnus();
         for (unsigned int i = 0; i < CCK_PER_FRAME - 2 * 227; i++)
         {
            Mb()->Tick();
            if (Mb()->GetPaula()->GetIntReqR() & intreq_bit)
            {
               pos.v = agnus->GetVerticalPos();
               pos.h = agnus->GetHorizontalPos();
               break;
            }
         }
         return pos;
      }

      TestEngineCpu engine_;
   };
}

// WAIT with a horizontal position : HP is in color clocks (bits 7-1 = H8..H2)
TEST(Copper, WAIT_horizontal)
{
   CopperRig rig;
   rig.Load({ 0x3061, 0xFFFE,          // WAIT line $30, h $60
              INTREQ, SET_COPER,
              0xFFFF, 0xFFFE });
   rig.Start();
   BeamPos pos = rig.RunUntil(0x0010);
   ASSERT_TRUE(pos.Found());
   EXPECT_EQ(pos.v, 0x30);
   EXPECT_GE(pos.h, 0x60);
   EXPECT_LE(pos.h, 0x6A);
}

// The classic PAL trick : WAIT $FFDF to reach line 255, then lines >= 256 compare on 8 bits
TEST(Copper, WAIT_PAL_line_256)
{
   CopperRig rig;
   rig.Load({ 0xFFDF, 0xFFFE,          // WAIT line 255, h $DE
              0x1001, 0xFFFE,          // WAIT line $10 (= 256 + 16)
              INTREQ, SET_COPER,
              0xFFFF, 0xFFFE });
   rig.Start();
   BeamPos pos = rig.RunUntil(0x0010);
   ASSERT_TRUE(pos.Found());
   EXPECT_EQ(pos.v, 256 + 0x10);
}

// SKIP not taken : the next instruction runs, and the list stays in sync
TEST(Copper, SKIP_not_taken)
{
   CopperRig rig;
   rig.Load({ 0x2001, 0xFFFE,          // WAIT line $20
              0xFF01, 0xFF01,          // SKIP if beam >= line $FF : false
              INTREQ, SET_SOFT,        // executed
              INTREQ, SET_COPER,       // executed
              0xFFFF, 0xFFFE });
   rig.Start();
   BeamPos pos = rig.RunUntil(0x0010);
   ASSERT_TRUE(pos.Found());
   EXPECT_EQ(pos.v, 0x20);
   EXPECT_EQ(rig.Mb()->GetPaula()->GetIntReqR() & 0x0004, 0x0004);
}

// SKIP taken : only the next instruction is skipped
TEST(Copper, SKIP_taken)
{
   CopperRig rig;
   rig.Load({ 0x2001, 0xFFFE,          // WAIT line $20
              0x1001, 0xFF01,          // SKIP if beam >= line $10 : true
              INTREQ, SET_SOFT,        // skipped
              INTREQ, SET_COPER,       // executed
              0xFFFF, 0xFFFE });
   rig.Start();
   BeamPos pos = rig.RunUntil(0x0010);
   ASSERT_TRUE(pos.Found());
   EXPECT_EQ(rig.Mb()->GetPaula()->GetIntReqR() & 0x0004, 0);
}

// MOVE cadence : one instruction = 2 fetches on even cycles = 4 color clocks
TEST(Copper, MOVE_cadence)
{
   CopperRig rig;
   rig.Load({ 0x3041, 0xFFFE,
              INTREQ, SET_SOFT,
              INTREQ, SET_COPER,
              0xFFFF, 0xFFFE });
   rig.Start();
   BeamPos first = rig.RunUntil(0x0004);
   BeamPos second = rig.RunUntil(0x0010);
   ASSERT_TRUE(first.Found());
   ASSERT_TRUE(second.Found());
   EXPECT_EQ(second.v, first.v);
   EXPECT_EQ(second.h - first.h, 4);
   EXPECT_EQ(first.h % 2, second.h % 2);
}

// COPCON gets the written value
TEST(Copper, COPCON)
{
   CopperRig rig;
   rig.Mb()->GetBus()->SetRGA(0x2E, 0x0002);
   EXPECT_EQ(rig.Mb()->GetAgnus()->GetCopper()->GetCon() & 0x2, 0x2);
   rig.Mb()->GetBus()->SetRGA(0x2E, 0x0000);
   EXPECT_EQ(rig.Mb()->GetAgnus()->GetCopper()->GetCon() & 0x2, 0x0);
}

// Protected registers : $40-$7E need CDANG, < $40 never allowed. A refused MOVE stops the Copper.
TEST(Copper, Danger)
{
   const std::vector<unsigned short> list_7e = { 0x2001, 0xFFFE, 0x007E, 0x4489, INTREQ, SET_COPER, 0xFFFF, 0xFFFE };
   const std::vector<unsigned short> list_20 = { 0x2001, 0xFFFE, 0x0020, 0x0000, INTREQ, SET_COPER, 0xFFFF, 0xFFFE };
   {
      CopperRig rig;      // $7E (DSKSYNC) without CDANG : Copper stops
      rig.Load(list_7e);
      rig.Start();
      EXPECT_FALSE(rig.RunUntil(0x0010).Found());
   }
   {
      CopperRig rig;      // $7E with CDANG : allowed
      rig.Load(list_7e);
      rig.Mb()->GetBus()->SetRGA(0x2E, 0x0002);
      rig.Start();
      EXPECT_TRUE(rig.RunUntil(0x0010).Found());
   }
   {
      CopperRig rig;      // $20 (DSKPTH) : never allowed, even with CDANG
      rig.Load(list_20);
      rig.Mb()->GetBus()->SetRGA(0x2E, 0x0002);
      rig.Start();
      EXPECT_FALSE(rig.RunUntil(0x0010).Found());
   }
   {
      CopperRig rig;      // $80 (COP1LCH) : always allowed, without CDANG
      rig.Load({ 0x2001, 0xFFFE, 0x0080, 0x0000, INTREQ, SET_COPER, 0xFFFF, 0xFFFE });
      rig.Start();
      EXPECT_TRUE(rig.RunUntil(0x0010).Found());
   }
}

// VHPOSR returns the horizontal counter in color clocks (H8..H1), not divided by 2
TEST(Agnus, VHPOSR)
{
   CopperRig rig;
   Agnus* agnus = rig.Mb()->GetAgnus();
   for (int i = 0; i < 1000; i++)
   {
      rig.Mb()->Tick();
      const unsigned short vhpos = agnus->GetVhpos();
      ASSERT_EQ(vhpos & 0xFF, agnus->GetHorizontalPos() & 0xFF);
      ASSERT_EQ(vhpos >> 8, agnus->GetVerticalPos() & 0xFF);
   }
}
