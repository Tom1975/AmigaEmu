
#ifdef _WIN32

#define _CRT_SECURE_NO_WARNINGS
#define _CRT_NONSTDC_NO_DEPRECATE
#endif

#include <iostream>
#include <filesystem>
#include <iterator>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "gtest/gtest.h"

#include "TestEngineCpu.h"


// Check bus read cycle
/*
TEST(DISABLED_Bus, Read)
{
   M68k *m68k = new M68k();
   Bus* bus = new Bus;
   m68k->SetBus(bus);
   bus->MemoryOverlay(false);
   unsigned char* ram = bus->GetRam();

   // Fetch 2 bytes, and check : 
   // Check every tick for external signals
   unsigned char jump[] = { 0x11, 0x11, 0x4E, 0xF8, 0x00, 0x00, 0x00, 0xD2 };
   memcpy(ram, jump, sizeof(jump));
   unsigned char opcode[] = { 0x4F,0xF9,0x00,0x04,0x00,0x00 };
   memcpy(&ram[0xD2], opcode, sizeof(opcode));
   m68k->Reset();

   m68k->Tick();  // FC and RW are set
   ASSERT_EQ(bus->GetRW(), Bus::ACTIVE);   
   m68k->Tick();  // Address is set
   ASSERT_EQ(bus->GetAddress(), 0x0000D2);   // Check Adress
   m68k->Tick();  // AS is active
   ASSERT_EQ(bus->GetAS(), Bus::ACTIVE);   // Check Adress
   m68k->Tick();  // Now, wait for DTACK
   unsigned int timeout = 0;
   m68k->Tick();
   while (bus->GetDTACK() != Bus::ACTIVE && timeout < 16)
   {
      m68k->Tick();
   }
   // One more operation
   m68k->Tick();
   // data should be correctly set
   m68k->Tick();
   ASSERT_EQ(bus->GetData(), 0x4FF9);   // Check Adress
   // As should go inactive, as well as DTACK
   m68k->Tick();  
   ASSERT_EQ(bus->GetAS(), Bus::INACTIVE);   // Check Adress
   ASSERT_EQ(bus->GetDTACK(), Bus::INACTIVE);   // Check Adress
}*/

TEST(Bus, Fetch)
{
   TestEngineCpu test_engine;
   unsigned short irc, ird, ir;

   unsigned char opcode[] = { 0x4F,0xF9,0x00,0x04,0x00,0x00 };
   test_engine.RunOpcode(opcode, sizeof(opcode), 0);
   // Check ird & irc
   test_engine.Get68k()->GetIR(irc, ird, ir);
   ASSERT_EQ(ird, 0x4FF9);
   ASSERT_EQ(irc, 0x0004);
}

// Reset with the overlay off, and at any point of a chip RAM access :
// the CPU has to restart from the ROM vectors, not from the RAM
TEST(Bus, Reset_RestartsFromRom)
{
   // ROM : SSP = $00040000, PC = $00FC0010, then NOP / BRA.S to itself
   std::vector<unsigned char> rom(256 * 1024, 0);
   const unsigned char vectors[] = { 0x00, 0x04, 0x00, 0x00, 0x00, 0xFC, 0x00, 0x10 };
   const unsigned char rom_code[] = { 0x4E, 0x71, 0x60, 0xFE };
   memcpy(&rom[0], vectors, sizeof(vectors));
   memcpy(&rom[0x10], rom_code, sizeof(rom_code));

   const std::string rom_path = (std::filesystem::temp_directory_path() / "amigacore_reset_test.rom").string();
   FILE* f = fopen(rom_path.c_str(), "wb");
   ASSERT_NE(f, nullptr);
   fwrite(&rom[0], 1, rom.size(), f);
   fclose(f);

   MOCFramebuffer framebuffer;
   HardwareInterface hardware;
   std::unique_ptr<Motherboard> motherboard(new Motherboard);
   const bool init_ok = motherboard->Init(&framebuffer, &hardware, nullptr, nullptr, rom_path.c_str());
   std::filesystem::remove(rom_path);
   ASSERT_TRUE(init_ok);

   for (unsigned int ticks = 0; ticks < 64; ticks++)
   {
      SCOPED_TRACE(ticks);

      // Program in chip RAM : MOVE.W $2000,D0 / BRA.S to the MOVE
      motherboard->Reset();
      Bus* bus = motherboard->GetBus();
      bus->MemoryOverlay(false);
      const unsigned char ram_vectors[] = { 0x00, 0x00, 0x30, 0x00, 0x00, 0x00, 0x10, 0x00 };
      const unsigned char ram_code[] = { 0x30, 0x39, 0x00, 0x00, 0x20, 0x00, 0x60, 0xF8 };
      memcpy(bus->GetRam(), ram_vectors, sizeof(ram_vectors));
      memcpy(bus->GetRam() + 0x1000, ram_code, sizeof(ram_code));
      motherboard->GetCpu()->Reset();
      for (unsigned int i = 0; i < 200 + ticks; i++)
         motherboard->TickDebug();
      ASSERT_LT(motherboard->GetCpu()->GetPc(), 0x2000u);

      motherboard->Reset();
      ASSERT_EQ(motherboard->GetCpu()->GetPc(), 0xFC0010u);
      ASSERT_EQ(motherboard->GetCpu()->GetDataSr() & 0xFF00, 0x2700);

      // First opcodes come from the ROM
      motherboard->GetCpu()->NewOpcodeStopped();
      unsigned int timeout = 0;
      while (!motherboard->GetCpu()->IsNewOpcode() && timeout++ < 1000)
         motherboard->TickDebug();
      unsigned short irc, ird, ir;
      motherboard->GetCpu()->GetIR(irc, ird, ir);
      ASSERT_EQ(ird, 0x4E71);
      ASSERT_EQ(irc, 0x60FE);
   }
}
