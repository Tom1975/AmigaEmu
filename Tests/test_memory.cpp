// Memory map : slow RAM ("trapdoor" A501 expansion) at $C00000.

#include <cstring>

#include "gtest/gtest.h"
#include "TestEngineCpu.h"

namespace
{
   // MOVE.L #$12345678,$C00100 ; MOVE.L $C00100,D1 ; MOVE.W #$C000,$C3F09A ; NOP
   const unsigned char CODE[] = {
      0x23, 0xFC, 0x12, 0x34, 0x56, 0x78, 0x00, 0xC0, 0x01, 0x00,
      0x22, 0x39, 0x00, 0xC0, 0x01, 0x00,
      0x33, 0xFC, 0xC0, 0x00, 0x00, 0xC3, 0xF0, 0x9A,
      0x4E, 0x71, 0x4E, 0x71, 0x4E, 0x71,
   };
}

TEST(Memory, SlowRam_512K)
{
   TestEngineCpu engine;
   memset(engine.GetRam(), 0, 512 * 1024);
   Bus* bus = engine.GetMotherboard()->GetBus();
   bus->SetSlowRamSize(512 * 1024);
   memset(bus->GetSlowRam(), 0, 512 * 1024);
   const unsigned short intena = engine.GetMotherboard()->GetPaula()->GetIntEna();

   engine.Get68k()->SetDataRegister(1, 0);
   engine.RunOpcode(CODE, sizeof(CODE), 1);
   engine.RunMoreOpcode(2);

   EXPECT_EQ(engine.Get68k()->GetDataRegister(1), 0x12345678u);
   const unsigned char* slow = bus->GetSlowRam();
   EXPECT_EQ(slow[0x100], 0x12);
   EXPECT_EQ(slow[0x103], 0x78);
   // Not a mirror of chip RAM
   EXPECT_EQ(engine.GetRam()[0x100], 0);
   // $C3F09A is slow RAM here, not a mirror of INTENA
   EXPECT_EQ(slow[0x3F09A], 0xC0);
   EXPECT_EQ(engine.GetMotherboard()->GetPaula()->GetIntEna(), intena);
   // Upper limit
   EXPECT_NE(bus->SlowRamPtr(0xC7FFFF), nullptr);
   EXPECT_EQ(bus->SlowRamPtr(0xC80000), nullptr);
}

TEST(Memory, No_SlowRam)
{
   TestEngineCpu engine;
   memset(engine.GetRam(), 0, 512 * 1024);
   Bus* bus = engine.GetMotherboard()->GetBus();
   bus->SetSlowRamSize(0);

   engine.Get68k()->SetDataRegister(1, 0xFFFFFFFF);
   engine.RunOpcode(CODE, sizeof(CODE), 1);
   engine.RunMoreOpcode(1);

   // Nothing at $C00000 : the write is lost and chip RAM is untouched
   EXPECT_NE(engine.Get68k()->GetDataRegister(1), 0x12345678u);
   EXPECT_EQ(engine.GetRam()[0x100], 0);
   EXPECT_EQ(bus->SlowRamPtr(0xC00100), nullptr);
}

// The 68000 has 24 address lines : the high byte of an address is ignored
TEST(Memory, Address24Bits)
{
   TestEngineCpu engine;
   unsigned char* ram = engine.GetRam();
   ram[0x2000] = 0x12;
   ram[0x2001] = 0x34;
   const unsigned char opcode[] = { 0x30, 0x39, 0xAB, 0x00, 0x20, 0x00 };     // MOVE.W $AB002000,D0
   engine.RunOpcode(opcode, sizeof(opcode), 1);
   EXPECT_EQ(engine.Get68k()->GetDataRegister(0) & 0xFFFF, 0x1234u);
}

// Reading a register which is not emulated (POT0DAT) without logger : no crash (found with Hybris)
TEST(Memory, UnhandledRegisterWithoutLogger)
{
   TestEngineCpu engine;
   const unsigned char opcode[] = { 0x30, 0x39, 0x00, 0xDF, 0xF0, 0x12 };     // MOVE.W $DFF012,D0
   engine.RunOpcode(opcode, sizeof(opcode), 1);
   EXPECT_EQ(engine.Get68k()->GetDataRegister(0) & 0xFFFF, 0u);
}
