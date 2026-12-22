// DIVU / DIVS and interrupt handling.
//
// Flags after a division overflow are "undefined" in the M68000 PRM; we use the values
// measured on a real 68000 : N=1, Z=0, V=1, C=0 (X unaffected), destination unchanged.

#include <cstring>

#include "gtest/gtest.h"
#include "TestEngineCpu.h"

namespace
{
   const unsigned short F_C = 0x01, F_V = 0x02, F_Z = 0x04, F_N = 0x08, F_X = 0x10;

   const unsigned char DIVU_D1_D2[] = { 0x84, 0xC1, 0x4E, 0x71, 0x4E, 0x71 };   // DIVU.W D1,D2 ; NOP ; NOP
   const unsigned char DIVS_D1_D2[] = { 0x85, 0xC1, 0x4E, 0x71, 0x4E, 0x71 };   // DIVS.W D1,D2 ; NOP ; NOP

   struct DivCase
   {
      unsigned int dividend;
      unsigned int divisor;
      unsigned int result;
      unsigned short flags;
   };

   void RunDiv(const unsigned char* opcode, size_t size, const DivCase& c, unsigned short ccr_in)
   {
      TestEngineCpu engine;
      memset(engine.GetRam(), 0, 512 * 1024);
      engine.Get68k()->SetDataRegister(1, c.divisor);
      engine.Get68k()->SetDataRegister(2, c.dividend);
      engine.Get68k()->SetDataSr(0x2700 | ccr_in);
      engine.RunOpcode(opcode, static_cast<unsigned int>(size), 1);

      EXPECT_EQ(engine.Get68k()->GetDataRegister(2), c.result)
         << std::hex << c.dividend << " / " << c.divisor;
      EXPECT_EQ(engine.Get68k()->GetDataSr() & 0x1F, c.flags | (ccr_in & F_X))
         << std::hex << c.dividend << " / " << c.divisor;
   }
}

TEST(Cpu68k, CPU_DIVU)
{
   const DivCase cases[] = {
      { 100003,     10,     0x00032710, 0 },                    // 10000 r 3
      { 0x00010000, 2,      0x00008000, F_N },                  // quotient bit 15 -> N
      { 5,          7,      0x00050000, F_Z },                  // 0 r 5
      { 0xFFFFFFFF, 0xFFFF, 0xFFFF0000 | 0xFFFF, F_V | F_N },   // 0x10001 : overflow, unchanged
      { 0x00100000, 1,      0x00100000, F_V | F_N },            // overflow, unchanged
      { 0xFFFE0001, 0xFFFF, 0x0000FFFF, F_N },                  // 0xFFFF r 0 : just fits
   };
   for (const auto& c : cases)
   {
      RunDiv(DIVU_D1_D2, sizeof(DIVU_D1_D2), c, 0);
      RunDiv(DIVU_D1_D2, sizeof(DIVU_D1_D2), c, F_X | F_C);     // X kept, C always cleared
   }
}

TEST(Cpu68k, CPU_DIVS)
{
   const DivCase cases[] = {
      { 100003,                     10,     0x00032710, 0 },        // 10000 r 3
      { static_cast<unsigned int>(-100003), 10, 0xFFFDD8F0, F_N },  // -10000 r -3
      { 100000,                     0xFFF9, 0x0005C833, F_N },      // / -7 = -14285 r 5
      { static_cast<unsigned int>(-7), 2,   0xFFFFFFFD, F_N },      // -3 r -1
      { 0x00100000,                 1,      0x00100000, F_V | F_N },// overflow, unchanged
      { 0x80000000,                 0xFFFF, 0x80000000, F_V | F_N },// -2^31 / -1 : overflow
      { 0x00007FFF,                 1,      0x00007FFF, 0 },        // 32767 : fits
      { 0xFFFF8000,                 1,      0x00008000, F_N },      // -32768 : fits
      { 0x00008000,                 1,      0x00008000, F_V | F_N },// +32768 : overflow
      { 0,                          0x1234, 0x00000000, F_Z },
   };
   for (const auto& c : cases)
   {
      RunDiv(DIVS_D1_D2, sizeof(DIVS_D1_D2), c, 0);
      RunDiv(DIVS_D1_D2, sizeof(DIVS_D1_D2), c, F_X | F_C);
   }
}

// Division by zero : exception vector 5, destination unchanged
TEST(Cpu68k, CPU_DIV_BY_ZERO)
{
   for (const unsigned char* opcode : { DIVU_D1_D2, DIVS_D1_D2 })
   {
      TestEngineCpu engine;
      unsigned char* ram = engine.GetRam();
      memset(ram, 0, 512 * 1024);
      // Vector 5 -> 0x5000
      ram[0x14] = 0x00; ram[0x15] = 0x00; ram[0x16] = 0x50; ram[0x17] = 0x00;
      ram[0x5000] = 0x4E; ram[0x5001] = 0x71;  // NOP

      engine.Get68k()->SetDataRegister(1, 0);
      engine.Get68k()->SetDataRegister(2, 0x12345678);
      engine.Get68k()->SetDataSr(0x2700);
      engine.RunOpcode(opcode, sizeof(DIVU_D1_D2), 1);

      EXPECT_EQ(engine.Get68k()->GetPc(), 0x5004u);     // + 4 for prefetch
      EXPECT_EQ(engine.Get68k()->GetDataRegister(2), 0x12345678u);
   }
}

// Taking an interrupt : the new mask replaces the old one (not ORed with it)
TEST(Cpu68k, CPU_INT_MASK)
{
   TestEngineCpu engine;
   unsigned char* ram = engine.GetRam();
   memset(ram, 0, 512 * 1024);
   const unsigned char nops[] = { 0x4E, 0x71, 0x4E, 0x71, 0x4E, 0x71, 0x4E, 0x71 };
   // Autovector level 5 (vector 29) -> 0x6000
   ram[0x74] = 0x00; ram[0x75] = 0x00; ram[0x76] = 0x60; ram[0x77] = 0x00;
   memcpy(&ram[0x6000], nops, sizeof(nops));

   engine.RunOpcode(nops, sizeof(nops), 1);
   engine.Get68k()->SetDataSsp(0x40000);
   engine.Get68k()->SetDataSr(0x2200);      // supervisor, mask 2
   engine.Get68k()->Int(5);
   engine.RunMoreOpcode(2);

   const unsigned int pc = engine.Get68k()->GetPc();
   EXPECT_GE(pc, 0x6000u);
   EXPECT_LE(pc, 0x6008u);
   EXPECT_EQ(engine.Get68k()->GetSr() & 0x0700, 0x0500);     // 2 | 5 would give 7
   EXPECT_EQ(engine.Get68k()->GetSr() & 0x2000, 0x2000);
   // Stacked SR is the old one
   const unsigned int ssp = engine.Get68k()->GetDataSsp();
   EXPECT_EQ(ssp, 0x40000u - 6);
   EXPECT_EQ((ram[ssp] << 8) | ram[ssp + 1], 0x2200);
}

// INTREQ : clearing one request must not clear EXTER (bit 13), which must be settable
TEST(Paula, INTREQ_EXTER)
{
   TestEngineCpu engine;
   Paula* paula = engine.GetMotherboard()->GetPaula();
   unsigned char* pin = engine.Get68k()->GetIntPin();

   paula->SetIntEna(0x8000 | 0x4000 | 0x2000 | 0x0008);   // INTEN, EXTER, PORTS
   paula->SetIntReq(0x8000 | 0x2000);                       // set EXTER by write
   EXPECT_EQ(paula->GetIntReqR() & 0x2000, 0x2000);
   EXPECT_EQ(*pin, 6);

   paula->Int(0x0008);                                      // PORTS
   paula->SetIntReq(0x0008);                                // acknowledge PORTS only
   EXPECT_EQ(paula->GetIntReqR() & 0x2008, 0x2000);         // EXTER still pending
   EXPECT_EQ(*pin, 6);

   paula->SetIntReq(0x2000);                                // acknowledge EXTER
   EXPECT_EQ(paula->GetIntReqR() & 0x3FFF, 0);
   EXPECT_EQ(*pin, 0);                                      // IPL released
}

// IPL follows the highest enabled request, and is released when INTEN is cleared
TEST(Paula, IPL_LEVELS)
{
   TestEngineCpu engine;
   Paula* paula = engine.GetMotherboard()->GetPaula();
   unsigned char* pin = engine.Get68k()->GetIntPin();

   paula->SetIntEna(0x8000 | 0x4000 | 0x0020 | 0x0080);     // INTEN, VERTB (3), AUD0 (4)
   paula->Int(0x0020);
   EXPECT_EQ(*pin, 3);
   paula->Int(0x0080);
   EXPECT_EQ(*pin, 4);
   paula->SetIntReq(0x0080);
   EXPECT_EQ(*pin, 3);
   paula->Int(0x0004);                                      // SOFT, not enabled
   EXPECT_EQ(*pin, 3);
   paula->SetIntEna(0x4000);                                // master disable
   EXPECT_EQ(*pin, 0);
}

// Illegal instructions : ILLEGAL, invalid effective address, Line A, Line F.
// Exception frame : SR at (SSP), address of the faulty opcode at (SSP+2).
TEST(Cpu68k, CPU_ILLEGAL)
{
   struct Case { unsigned char op_hi, op_lo; unsigned int vector; const char* name; };
   const Case cases[] = {
      { 0x4A, 0xFC, 4, "ILLEGAL" },
      { 0xC8, 0xFF, 4, "AND.W <invalid ea>,D4" },
      { 0x4E, 0x7B, 4, "MOVEC (68010+)" },
      { 0xA0, 0x00, 10, "Line A" },
      { 0xF2, 0x00, 11, "Line F" },
   };
   for (const Case& c : cases)
   {
      TestEngineCpu engine;
      unsigned char* ram = engine.GetRam();
      memset(ram, 0, 512 * 1024);
      const unsigned int handler = 0x7000;
      ram[c.vector * 4 + 2] = handler >> 8;
      ram[c.vector * 4 + 3] = handler & 0xFF;
      ram[handler] = 0x4E; ram[handler + 1] = 0x71;
      ram[handler + 2] = 0x4E; ram[handler + 3] = 0x71;

      const unsigned char code[] = { 0x4E, 0x71, c.op_hi, c.op_lo, 0x00, 0x00, 0x00, 0x00, 0x4E, 0x71 };
      engine.RunOpcode(code, sizeof(code), 1);        // NOP at 0xD2
      engine.Get68k()->SetDataSsp(0x40000);
      engine.Get68k()->SetDataSr(0x0300);              // user mode
      engine.RunMoreOpcode(1);

      const unsigned int pc = engine.Get68k()->GetPc();
      EXPECT_GE(pc, handler) << c.name;
      EXPECT_LE(pc, handler + 4) << c.name;
      EXPECT_EQ(engine.Get68k()->GetSr() & 0x2000, 0x2000) << c.name;
      const unsigned int ssp = engine.Get68k()->GetDataSsp();
      ASSERT_EQ(ssp, 0x40000u - 6) << c.name;
      EXPECT_EQ((ram[ssp] << 8) | ram[ssp + 1], 0x0300) << c.name;
      const unsigned int stacked_pc = (ram[ssp + 2] << 24) | (ram[ssp + 3] << 16) | (ram[ssp + 4] << 8) | ram[ssp + 5];
      EXPECT_EQ(stacked_pc, 0xD4u) << c.name;
   }
}

// MOVE.W D0,<invalid destination> (mode 7, reg 5 does not exist) : illegal, the handler runs normally
TEST(Cpu68k, CPU_ILLEGAL_MOVE_DESTINATION)
{
   TestEngineCpu engine;
   unsigned char* ram = engine.GetRam();
   memset(ram, 0, 512 * 1024);
   ram[4 * 4 + 2] = 0x70; ram[4 * 4 + 3] = 0x00;
   // Handler : MOVEQ #1,D1 ; NOP ; NOP
   ram[0x7000] = 0x72; ram[0x7001] = 0x01;
   ram[0x7002] = 0x4E; ram[0x7003] = 0x71;
   ram[0x7004] = 0x4E; ram[0x7005] = 0x71;

   const unsigned char code[] = { 0x4E, 0x71, 0x3B, 0xC0, 0x4E, 0x71, 0x4E, 0x71 };   // NOP ; MOVE.W D0,<7/5>
   engine.RunOpcode(code, sizeof(code), 1);
   engine.Get68k()->SetDataSsp(0x40000);
   engine.Get68k()->SetDataSr(0x2700);
   engine.Get68k()->SetDataRegister(1, 0);
   engine.RunMoreOpcode(3);
   EXPECT_EQ(engine.Get68k()->GetDataRegister(1), 1u);     // handler ran its MOVEQ
   EXPECT_EQ(engine.Get68k()->GetDataSsp(), 0x40000u - 6);
}
