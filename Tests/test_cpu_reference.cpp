#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "gtest/gtest.h"

#include "TestEngineCpu.h"

///////////////////////////////////////////////////////////////////////////////////
// Every form of every 68000 instruction, compared with a reference core (Musashi).
// Each case runs one instruction at $1000, from one of two sets of registers and a RAM filled with a known pattern.
// The table only gives what the instruction changes : anything else must stay as it was.
struct ReferenceCase
{
   const char* name;
   unsigned short code[3];
   unsigned int registers;    // Set of registers
   unsigned short sr_in;
   unsigned short sr_out;
   unsigned short sr_mask;    // Flags which are defined by the instruction
   unsigned int pc_out;
   const char* changes;       // "register=value address:bytes", hexadecimal
};

static const ReferenceCase reference_cases[] = {
#include "Ressources/cpu_reference.inc"
};

static const unsigned int reference_registers[2][15] = {
   { 0x00000001, 0x80FF7F80, 0x12345678, 0x0000000A, 0xFFFFFFFE, 0x00028000, 0x99998899, 0x00000003,
     0x20010, 0x21020, 0x22030, 0x23040, 0x24050, 0x25060, 0x26070 },
   { 0xFFFF8000, 0x00000021, 0x7FFFFFFF, 0x00010000, 0x00000910, 0xFFFFFFFF, 0x00000000, 0x45671234,
     0x28010, 0x29020, 0x2A030, 0x2B040, 0x2C050, 0x2D060, 0x2E070 },
};
static const unsigned int reference_usp = 0x2F000;
static const unsigned int reference_ssp = 0x31000;
static const unsigned int ram_size = 512 * 1024;

static std::vector<unsigned char> ReferenceRam()
{
   std::vector<unsigned char> ram(ram_size);
   for (unsigned int a = 0; a < ram_size; a++)
      ram[a] = static_cast<unsigned char>((a * 0x9D) ^ (a >> 5) ^ ((a >> 9) * 0x35));
   auto write32 = [&](unsigned int address, unsigned int value)
   {
      for (int i = 0; i < 4; i++) ram[address + i] = static_cast<unsigned char>(value >> (24 - 8 * i));
   };
   write32(0, 0x30000);
   write32(4, 0x1000);
   for (unsigned int vector = 2; vector < 64; vector++) write32(vector * 4, 0x3000 + vector * 16);
   // Return addresses (RTS in user mode, RTE and RTR in supervisor mode)
   write32(reference_usp, 0x5000);
   ram[reference_ssp] = 0x00;
   ram[reference_ssp + 1] = 0x1F;
   write32(reference_ssp + 2, 0x5000);
   return ram;
}

TEST(CpuReference, AllInstructions)
{
   TestEngineCpu test_engine;
   M68k* m68k = test_engine.Get68k();
   Bus* bus = test_engine.GetBus();
   unsigned char* ram = bus->GetRam();
   const std::vector<unsigned char> initial_ram = ReferenceRam();
   std::vector<unsigned char> expected_ram;
   unsigned int failures = 0;

   for (const ReferenceCase& test : reference_cases)
   {
      const unsigned short words[4] = { test.code[0], test.code[1], test.code[2], 0x0004 };
      memcpy(ram, initial_ram.data(), ram_size);
      for (int i = 0; i < 4; i++)
      {
         ram[0x1000 + i * 2] = static_cast<unsigned char>(words[i] >> 8);
         ram[0x1001 + i * 2] = static_cast<unsigned char>(words[i]);
      }
      expected_ram.assign(ram, ram + ram_size);

      // Initial and expected state
      std::map<std::string, unsigned int> state;
      for (int i = 0; i < 15; i++)
         state[std::string(i < 8 ? "D" : "A") + std::to_string(i & 7)] = reference_registers[test.registers][i];
      state["USP"] = reference_usp;
      state["SSP"] = reference_ssp;

      std::istringstream changes(test.changes);
      for (std::string change; changes >> change; )
      {
         const size_t separator = change.find_first_of("=:");
         const std::string value = change.substr(separator + 1);
         if (change[separator] == '=')
         {
            state[change.substr(0, separator)] = strtoul(value.c_str(), nullptr, 16);
         }
         else
         {
            const unsigned int address = strtoul(change.c_str(), nullptr, 16);
            for (size_t i = 0; i < value.size() / 2; i++)
               expected_ram[address + i] = static_cast<unsigned char>(strtoul(value.substr(i * 2, 2).c_str(), nullptr, 16));
         }
      }

      // Run
      bus->Reset();
      bus->MemoryOverlay(false);
      m68k->Reset();
      m68k->NewOpcodeStopped();
      for (int i = 0; i < 8; i++) m68k->SetDataRegister(i, reference_registers[test.registers][i]);
      for (int i = 0; i < 7; i++) m68k->SetAddressRegister(i, reference_registers[test.registers][8 + i]);
      m68k->SetDataUsp(reference_usp);
      m68k->SetDataSsp(reference_ssp);
      m68k->SetDataSr(test.sr_in);
      bool finished = true;
      for (int step = 0; step < 2 && finished; step++)
      {
         unsigned int ticks = 0;
         do
         {
            test_engine.GetMotherboard()->TickDebug();
         } while (!m68k->IsNewOpcode() && ++ticks < 20000);
         finished = m68k->IsNewOpcode();
         m68k->NewOpcodeStopped();
      }

      // Compare
      std::ostringstream errors;
      errors << std::hex;
      auto compare = [&](const std::string& what, unsigned int value, unsigned int expected)
      {
         if (value != expected) errors << " " << what << "=" << value << " (expected " << expected << ")";
      };
      if (!finished) errors << " never ends";
      for (int i = 0; i < 8; i++) compare("D" + std::to_string(i), m68k->GetDataRegister(i), state["D" + std::to_string(i)]);
      for (int i = 0; i < 7; i++) compare("A" + std::to_string(i), m68k->GetAddressRegister(i), state["A" + std::to_string(i)]);
      compare("USP", m68k->GetDataUsp(), state["USP"]);
      compare("SSP", m68k->GetDataSsp(), state["SSP"]);
      compare("SR", m68k->GetDataSr() & test.sr_mask, test.sr_out & test.sr_mask);
      compare("PC", m68k->GetPc() - 4, test.pc_out);
      if (memcmp(ram, expected_ram.data(), ram_size) != 0)
      {
         for (unsigned int a = 0, shown = 0; a < ram_size && shown < 4; a++)
            if (ram[a] != expected_ram[a]) { compare("ram", ram[a], expected_ram[a]); errors << " at " << a; shown++; }
      }
      if (!errors.str().empty())
      {
         ADD_FAILURE() << test.name << " (" << std::hex << test.code[0] << " " << test.code[1] << " " << test.code[2] << ") :" << errors.str();
         if (++failures == 20) FAIL() << "Too many errors";
      }
   }
}

///////////////////////////////////////////////////////////////////////////////////
// Durations, in CPU clocks (M68000 User's Manual, section 8). DMA is off : the bus is free.
static unsigned int Duration(const std::vector<unsigned short>& code, unsigned int d0, unsigned int d1, unsigned short sr = 0x2700)
{
   TestEngineCpu test_engine;
   M68k* m68k = test_engine.Get68k();
   unsigned char* ram = test_engine.GetBus()->GetRam();
   const unsigned char boot[] = { 0x00, 0x03, 0x00, 0x00, 0x00, 0x00, 0x10, 0x00 };
   memcpy(ram, boot, sizeof(boot));
   for (size_t i = 0; i < code.size(); i++)
   {
      ram[0x1000 + i * 2] = static_cast<unsigned char>(code[i] >> 8);
      ram[0x1001 + i * 2] = static_cast<unsigned char>(code[i]);
   }
   test_engine.GetBus()->MemoryOverlay(false);
   m68k->Reset();
   m68k->SetDataSr(sr);
   m68k->SetDataRegister(0, d0);
   m68k->SetDataRegister(1, d1);
   m68k->SetAddressRegister(0, 0x20000);
   m68k->SetAddressRegister(1, 0x21000);

   unsigned int clocks = 0;
   for (int step = 0; step < 2; step++)
   {
      m68k->NewOpcodeStopped();
      clocks = 0;
      do
      {
         // 8 half periods of 28 MHz for each CPU clock
         for (int i = 0; i < 8; i++) test_engine.GetMotherboard()->TickDebug();
         clocks++;
      } while (!m68k->IsNewOpcode() && clocks < 2000);
   }
   return clocks;
}

TEST(CpuReference, Durations)
{
   const struct { const char* name; std::vector<unsigned short> code; unsigned int d0, d1, clocks; } cases[] = {
      { "nop", { 0x4E71 }, 0, 0, 4 },
      { "move.w d0,d1", { 0x3200 }, 0, 0, 4 },
      { "move.w (a0),d1", { 0x3210 }, 0, 0, 8 },
      { "move.w -(a0),d1", { 0x3220 }, 0, 0, 10 },
      { "move.l (a0)+,(a1)+", { 0x22D8 }, 0, 0, 20 },
      { "add.l d0,d1", { 0xD280 }, 0, 0, 8 },
      { "add.l (a0),d1", { 0xD290 }, 0, 0, 14 },
      { "addq.w #1,d0", { 0x5240 }, 0, 0, 4 },
      { "addq.l #1,d0", { 0x5280 }, 0, 0, 8 },
      { "cmp.w d0,d1", { 0xB240 }, 0, 0, 4 },
      { "cmpi.w #0,d0", { 0x0C40, 0 }, 0, 0, 8 },
      { "tst.w (a0)", { 0x4A50 }, 0, 0, 8 },
      { "lea 8(a0),a1", { 0x43E8, 8 }, 0, 0, 8 },
      { "bra.s", { 0x6010 }, 0, 0, 10 },
      { "bne.s taken", { 0x6610 }, 0, 0, 10 },
      { "beq.s not taken", { 0x6710 }, 0, 0, 8 },
      { "beq.w not taken", { 0x6700, 0x10 }, 0, 0, 12 },
      { "dbf taken", { 0x51C8, 0xFFFE }, 5, 0, 10 },
      { "dbf expired", { 0x51C8, 0xFFFE }, 0, 0, 14 },
      { "dbt", { 0x50C8, 0xFFFE }, 5, 0, 12 },
      { "bsr.s", { 0x6110 }, 0, 0, 18 },
      { "jmp (a0)", { 0x4ED0 }, 0, 0, 8 },
      { "jmp $2000.l", { 0x4EF9, 0, 0x2000 }, 0, 0, 12 },
      { "jsr 8(a0)", { 0x4EA8, 8 }, 0, 0, 18 },
      { "lsr.w #1,d0", { 0xE248 }, 0, 0, 8 },
      { "lsl.l #8,d0", { 0xE188 }, 0, 0, 24 },
      { "lsr.w d1,d0", { 0xE268 }, 0, 20, 46 },
      { "mulu d0,d1, no bit set", { 0xC2C0 }, 0, 1, 38 },
      { "mulu d0,d1, all bits set", { 0xC2C0 }, 0xFFFF, 1, 70 },
      { "muls d0,d1, 5555", { 0xC3C0 }, 0x5555, 1, 70 },
      { "divu d0,d1, overflow", { 0x82C0 }, 1, 0x10000, 10 },
      { "divu d0,d1, shortest", { 0x82C0 }, 0xFFFF, 0xFFFE0001, 76 },
      { "divu d0,d1, longest", { 0x82C0 }, 1, 0, 136 },
      { "trap #0", { 0x4E40 }, 0, 0, 34 },
   };
   for (const auto& test : cases)
      EXPECT_EQ(Duration(test.code, test.d0, test.d1), test.clocks) << test.name;
}

///////////////////////////////////////////////////////////////////////////////////
// Address error : word access at an odd address
namespace
{
   class AddressErrorTest : public ::testing::Test
   {
   protected:
      static const unsigned int HANDLER = 0x3000;

      // Program at $1000. The handler (vector 3) has only a NOP
      void Start(const std::vector<unsigned short>& code, unsigned int ssp = 0x8000)
      {
         ram_ = engine_.GetRam();
         memset(ram_, 0, 0x10000);
         Write32(0, ssp);
         Write32(4, 0x1000);
         Write32(3 * 4, HANDLER);
         unsigned int address = 0x1000;
         for (unsigned short word : code)
         {
            ram_[address++] = static_cast<unsigned char>(word >> 8);
            ram_[address++] = static_cast<unsigned char>(word);
         }
         for (unsigned int a : { HANDLER, HANDLER + 2, 0x2000u, 0x2002u })
         {
            ram_[a] = 0x4E;
            ram_[a + 1] = 0x71;
         }
         engine_.GetBus()->MemoryOverlay(false);
         cpu_ = engine_.Get68k();
         cpu_->Reset();
         cpu_->NewOpcodeStopped();
      }
      // Runs until an instruction starts at this address
      bool RunTo(unsigned int address)
      {
         for (int i = 0; i < 100000 && !cpu_->IsHalted(); i++)
         {
            engine_.GetMotherboard()->TickDebug();
            if (cpu_->IsSnapshotPoint() && cpu_->GetInstructionAddress() == address)
               return true;
         }
         return false;
      }
      void Write32(unsigned int address, unsigned int value)
      {
         for (int i = 0; i < 4; i++)
            ram_[address + i] = static_cast<unsigned char>(value >> (24 - 8 * i));
      }
      unsigned int Read16(unsigned int address) { return (ram_[address] << 8) | ram_[address + 1]; }
      unsigned int Read32(unsigned int address) { return (Read16(address) << 16) | Read16(address + 2); }

      TestEngineCpu engine_;
      M68k* cpu_ = nullptr;
      unsigned char* ram_ = nullptr;
   };
}

// BRA.S to an odd address : complete stack frame
TEST_F(AddressErrorTest, Branch)
{
   Start({ 0x601D });
   ASSERT_TRUE(RunTo(HANDLER));
   const unsigned int ssp = cpu_->GetDataSsp();
   ASSERT_EQ(ssp, 0x8000u - 14);
   EXPECT_EQ(Read16(ssp) & 0x1F, 0x16u);           // Read, supervisor program
   EXPECT_EQ(Read32(ssp + 2), 0x101Fu);            // Address of the access
   EXPECT_EQ(Read16(ssp + 6), 0x601Du);            // Opcode
   EXPECT_EQ(Read16(ssp + 8) & 0xFF00, 0x2700u);   // SR
   EXPECT_EQ(Read32(ssp + 10), 0x1002u);           // PC
}

// Every way to jump, and the data accesses
TEST_F(AddressErrorTest, JumpsAndData)
{
   const std::vector<std::vector<unsigned short>> programs = {
      { 0x4EF8, 0x2001 },                          // JMP $2001.W
      { 0x4EB8, 0x2001 },                          // JSR $2001.W
      { 0x4879, 0x0000, 0x2001, 0x4E75 },          // PEA $2001 ; RTS
      { 0x4879, 0x0000, 0x2001, 0x40E7, 0x4E73 },  // PEA $2001 ; MOVE SR,-(A7) ; RTE
      { 0x3038, 0x2001 },                          // MOVE.W $2001.W,D0
      { 0x2038, 0x2001 },                          // MOVE.L $2001.W,D0
      { 0x31C0, 0x4001 },                          // MOVE.W D0,$4001.W
      { 0x21C0, 0x4001 },                          // MOVE.L D0,$4001.W
   };
   for (size_t i = 0; i < programs.size(); i++)
   {
      Start(programs[i]);
      EXPECT_TRUE(RunTo(HANDLER)) << i;
      EXPECT_EQ(Read32(cpu_->GetDataSsp() + 2), (i < 6) ? 0x2001u : 0x4001u) << i;
      EXPECT_EQ(Read16(cpu_->GetDataSsp()) & 0x17, (i < 4) ? 0x16u : ((i < 6) ? 0x15u : 0x05u)) << i;
      EXPECT_EQ(Read32(0x4000), 0u) << i;          // Nothing is written
   }
}

// Bytes can be anywhere
TEST_F(AddressErrorTest, BytesAreAllowed)
{
   Start({ 0x1038, 0x2001, 0x11C0, 0x4001, 0x4EF8, 0x2000 });
   EXPECT_TRUE(RunTo(0x2000));
   EXPECT_EQ(ram_[0x4001], 0x71);
}

// Shadow of the Beast : the handler drops the frame and goes on
TEST_F(AddressErrorTest, HandlerGoesOn)
{
   Start({ 0x601D });
   const unsigned char handler[] = { 0xDE, 0xFC, 0x00, 0x0E, 0x4E, 0xF9, 0x00, 0x00, 0x20, 0x00 };   // ADDA.W #14,A7 ; JMP $2000
   memcpy(&ram_[HANDLER], handler, sizeof(handler));
   ASSERT_TRUE(RunTo(0x2000));
   EXPECT_EQ(cpu_->GetDataSsp(), 0x8000u);
}

// The frame cannot be stacked : the CPU stops, until a reset
TEST_F(AddressErrorTest, DoubleFault)
{
   Start({ 0x601D }, 0x8001);
   EXPECT_FALSE(RunTo(HANDLER));
   EXPECT_TRUE(cpu_->IsHalted());
   Start({ 0x4EF8, 0x2000 });
   EXPECT_TRUE(RunTo(0x2000));
}
