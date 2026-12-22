
#ifdef _WIN32

#define _CRT_SECURE_NO_WARNINGS
#define _CRT_NONSTDC_NO_DEPRECATE
#endif

#include <iostream>
#include <filesystem>
#include <iterator>

#include "gtest/gtest.h"

#include "TestEngineCpu.h"
#include "AddressingModeFactory.h"

///////////////////////////////////////////////////////////////////////////////////
// CMP
TEST(DISABLED_Cpu68k, CPU_CMP)
{
   // TODO
}

///////////////////////////////////////////////////////////////////////////////////
// CMPA
TEST(DISABLED_Cpu68k, CPU_CMPA)
{
   // TODO
}

///////////////////////////////////////////////////////////////////////////////////
// CMPI
TEST(Cpu68k, CPU_CMPI)
{
   // CMPI.B #data, D0 with D0 = $3F
   const struct { unsigned char data; unsigned short flags; } cases[] = {
      { 0x3F, 0x4 }, //  !N, Z, !V, !C
      { 0x40, 0x9 }, //  N, !Z, !V, C
      { 0x3E, 0x0 }, //  !N, !Z, !V, !C
   };
   for (const auto& test : cases)
   {
      TestEngineCpu test_engine;
      test_engine.Get68k()->SetDataRegister(0, 0x3F);
      test_engine.Get68k()->SetDataSr(0x2000);
      const unsigned char opcode[] = { 0x0C, 0x00, 0x00, test.data };
      test_engine.RunOpcode(opcode, sizeof(opcode), 1);
      ASSERT_EQ(test_engine.Get68k()->GetDataSr() & 0x1F, test.flags);
      ASSERT_EQ(test_engine.Get68k()->GetDataRegister(0), 0x3F);
   }
}

TEST(Cpu68k, CPU_CMP_b_An_p_D) // CMP.B (A2)+, D1
{
   TestEngineCpu test_engine;
   test_engine.Get68k()->SetAddressRegister(2, 0x200);
   test_engine.Get68k()->SetDataRegister(1, 0x00);
   test_engine.Get68k()->SetDataSr(0x2000);
   unsigned char* ram = test_engine.GetRam();
   for (int i = 0; i < 0x10; i++)
   {
      ram[0x200+i] = i;
   }
   
   unsigned char opcode[] = { 0xB2, 0x1A}; // CMP.B (A2)+, D1
   test_engine.RunOpcode(opcode, sizeof(opcode), 1);

   ASSERT_EQ(test_engine.Get68k()->GetAddressRegister(2), 0x201);
   ASSERT_EQ(test_engine.Get68k()->GetDataSr(), 0x2004);
}

///////////////////////////////////////////////////////////////////////////////////
// CMPM
TEST(DISABLED_Cpu68k, CPU_CMPM)
{
   // TODO
}

