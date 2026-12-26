// Snapshots : the machine restored must do exactly the same thing as the one saved, to the last bit

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <memory>
#include <new>
#include <string>
#include <vector>

#include "gtest/gtest.h"
#include "Snapshot.h"
#include "TestEngineCpu.h"

namespace
{
   typedef std::vector<unsigned char> File;

   // 256 KB ROM : the CPU computes and uses its stack, a level 3 interrupt starts a blit at each frame
   std::string MakeRom(const char* name, unsigned char revision)
   {
      std::vector<unsigned char> rom(256 * 1024, 0);
      auto put = [&rom](size_t offset, std::initializer_list<unsigned int> words)
      {
         for (unsigned int w : words)
         {
            rom[offset++] = static_cast<unsigned char>(w >> 8);
            rom[offset++] = static_cast<unsigned char>(w);
         }
      };
      put(0, { 0x0004, 0x0000, 0x00FC, 0x0020, 0, 0, 34, revision });
      put(0x20, {
         0x13FC, 0x0003, 0x00BF, 0xE201,     // MOVE.B #3,$BFE201    ROM overlay off
         0x13FC, 0x0002, 0x00BF, 0xE001,     // MOVE.B #2,$BFE001
         0x21FC, 0x00FC, 0x0100, 0x006C,     // MOVE.L #$FC0100,$6C.W
         0x41F9, 0x00DF, 0xF000,             // LEA $DFF000,A0
         0x317C, 0xC020, 0x009A,             // MOVE.W #$C020,INTENA(A0)
         0x317C, 0x83D1, 0x0096,             // MOVE.W #$83D1,DMACON(A0)
         0x46FC, 0x2000,                     // MOVE #$2000,SR
         0x5280,                             // ADDQ.L #1,D0
         0xC2C0,                             // MULU D0,D1
         0xD280,                             // ADD.L D0,D1
         0x21C1, 0x1000,                     // MOVE.L D1,$1000.W
         0x2F01,                             // MOVE.L D1,-(A7)
         0x241F,                             // MOVE.L (A7)+,D2
         0x60F0 });                          // BRA.S : ADDQ
      put(0x100, {
         0x52B8, 0x2000,                     // ADDQ.L #1,$2000.W
         0x33FC, 0x0020, 0x00DF, 0xF09C,     // MOVE.W #$20,INTREQ
         0x317C, 0x0808, 0x0058,             // MOVE.W #$808,BLTSIZE(A0)
         0x4E73 });                          // RTE
      const std::string path = (std::filesystem::temp_directory_path() / name).string();
      FILE* f = fopen(path.c_str(), "wb");
      EXPECT_NE(f, nullptr);
      fwrite(rom.data(), 1, rom.size(), f);
      fclose(f);
      return path;
   }

   class Machine
   {
   public:
      explicit Machine(unsigned char revision = 1)
      {
         const std::string path = MakeRom("amigacore_snapshot_test.rom", revision);
         EXPECT_TRUE(motherboard->Init(&frame, &hardware, nullptr, nullptr, path.c_str()));
         std::filesystem::remove(path);
         motherboard->PowerOn();
      }

      // Everything works at the same time
      void Start()
      {
         motherboard->GetBus()->SetSlowRamSize(512 * 1024);
         Run(2000);
         unsigned char* ram = motherboard->GetBus()->GetRam();
         const unsigned char copper[] = { 0x01, 0x80, 0x0F, 0x00, 0x60, 0x01, 0xFF, 0xFE, 0x01, 0x80, 0x00, 0x0F, 0xFF, 0xFF, 0xFF, 0xFE };
         memcpy(&ram[0x3000], copper, sizeof(copper));
         for (unsigned int i = 0; i < 0x8000; i++)
            ram[0x10000 + i] = static_cast<unsigned char>(i * 7 + (i >> 8));
         Bus* bus = motherboard->GetBus();
         const unsigned short registers[][2] = {
            { 0x80, 0 }, { 0x82, 0x3000 }, { 0x88, 0 },                                                      // Copper
            { 0x40, 0x09F0 }, { 0x42, 0 }, { 0x44, 0xFFFF }, { 0x46, 0xFFFF }, { 0x64, 0 }, { 0x66, 0 },     // Blitter
            { 0x50, 1 }, { 0x52, 0 }, { 0x54, 3 }, { 0x56, 0 },
            { 0xA0, 1 }, { 0xA2, 0x1000 }, { 0xA4, 100 }, { 0xA6, 300 }, { 0xA8, 40 },                       // Audio
            { 0x8E, 0x2C81 }, { 0x90, 0x2CC1 }, { 0x92, 0x38 }, { 0x94, 0xD0 }, { 0x100, 0x2200 },           // Bitplanes
            { 0xE0, 1 }, { 0xE2, 0 }, { 0xE4, 1 }, { 0xE6, 0x2000 } };
         for (const auto& r : registers)
            bus->SetRGA(r[0], r[1]);

         std::vector<unsigned char> adf(80 * 2 * 11 * 512);
         for (size_t i = 0; i < adf.size(); i++)
            adf[i] = static_cast<unsigned char>(i * 13 + (i >> 9));
         Disk* disk = new Disk;
         EXPECT_TRUE(disk->LoadADF(adf.data(), adf.size()));
         motherboard->GetDiskController()->GetDiskDrive(0)->InsertDisk(disk);
         CIA8520* cia = motherboard->GetCiaB();
         cia->Out(3, 0xFF);
         cia->Out(1, 0x7F);
         cia->Out(1, 0x77);
         DiskDma(false);
         motherboard->GetCiaA()->Out(4, 0x34);
         motherboard->GetCiaA()->Out(5, 0x12);
         motherboard->GetCiaA()->Out(0xE, 0x11);
         motherboard->GetKeyboard()->KeyEvent(0x20, true);
      }

      void DiskDma(bool write)
      {
         Bus* bus = motherboard->GetBus();
         bus->SetRGA(0x9E, 0x9100);
         bus->SetRGA(0x20, write ? 1 : 6);
         bus->SetRGA(0x22, 0);
         bus->SetRGA(0x24, (write ? 0xC000 : 0x8000) | 6000);
         bus->SetRGA(0x24, (write ? 0xC000 : 0x8000) | 6000);
      }

      void Run(int ticks)
      {
         for (int i = 0; i < ticks; i++)
            motherboard->Tick();
      }

      File Save()
      {
         File file;
         std::string error;
         EXPECT_TRUE(Snapshot::Save(*motherboard, file, error)) << error;
         motherboard->FinishTick();
         return file;
      }

      bool Load(const File& file)
      {
         error.clear();
         return Snapshot::Load(*motherboard, file, error);
      }

      MOCFramebuffer frame;
      HardwareInterface hardware;
      std::unique_ptr<Motherboard> motherboard = std::make_unique<Motherboard>();
      std::string error;
   };
}

// At many different moments : the two machines stay the same, and still are later
TEST(Snapshot, SameFuture)
{
   Machine original;
   original.Start();
   Machine copy;
   int blits = 0, reads = 0;
   for (int i = 0; i < 60; i++)
   {
      original.Run(7001 + i * 13);
      if (i == 30)
         original.DiskDma(true);
      blits += original.motherboard->GetAgnus()->GetBlitter()->IsBusy() ? 1 : 0;
      const File file = original.Save();
      ASSERT_TRUE(copy.Load(file)) << copy.error;
      original.Run(3000);
      copy.Run(3000);
      reads += original.motherboard->GetDiskController()->GetDiskDrive(0)->IsReady() ? 1 : 0;
      ASSERT_TRUE(original.Save() == copy.Save()) << "snapshot " << i;
   }
   EXPECT_GT(blits, 0);

   // One second later
   original.Run(3546895);
   copy.Run(3546895);
   EXPECT_TRUE(original.Save() == copy.Save());
   const unsigned char* ram = copy.motherboard->GetBus()->GetRam();
   EXPECT_GT((ram[0x2002] << 8) | ram[0x2003], 50);         // The interrupts go on
}

// Memory, disk (with what the Amiga wrote on it), slow RAM : nothing comes from the machine that loads
TEST(Snapshot, OtherMachine)
{
   Machine original;
   original.Start();
   original.motherboard->GetBus()->GetSlowRam()[1234] = 0x5A;
   original.DiskDma(true);
   original.Run(700000);
   const File file = original.Save();

   Machine copy;
   ASSERT_EQ(copy.motherboard->GetBus()->GetSlowRamSize(), 0u);
   ASSERT_TRUE(copy.Load(file)) << copy.error;
   EXPECT_EQ(copy.motherboard->GetBus()->GetSlowRamSize(), 512u * 1024);
   EXPECT_EQ(copy.motherboard->GetBus()->GetSlowRam()[1234], 0x5A);
   EXPECT_TRUE(copy.motherboard->GetDiskController()->GetDiskDrive(0)->IsDiskOn());
}

// UAE state files : hunks one after the other, up to END
TEST(Snapshot, Container)
{
   Machine machine;
   machine.Start();
   const File file = machine.Save();
   std::string names;
   size_t position = 0;
   while (position + 12 <= file.size())
   {
      names.append(file.begin() + position, file.begin() + position + 4);
      const size_t size = (file[position + 4] << 24) | (file[position + 5] << 16) | (file[position + 6] << 8) | file[position + 7];
      ASSERT_GE(size, 12u);
      if (names.compare(names.size() - 4, 4, "CPU ") == 0)
         EXPECT_EQ((file[position + 14] << 8) | file[position + 15], 68000 & 0xFFFF);
      position += (size + 3) / 4 * 4;
   }
   EXPECT_EQ(position, file.size());
   EXPECT_EQ(names, "ASF CPU CRAMBRAMROM AEMUEND ");
}

// A bad file is refused, and the machine goes on as if nothing happened
TEST(Snapshot, BadFiles)
{
   Machine original, machine, witness;
   original.Start();
   const File file = original.Save();
   machine.Run(10000);
   witness.Run(10000);

   EXPECT_FALSE(machine.Load(File()));
   EXPECT_FALSE(machine.Load(File(100, 0)));
   for (size_t size : { size_t(11), size_t(60), size_t(600000), file.size() - 12, file.size() - 1 })
      EXPECT_FALSE(machine.Load(File(file.begin(), file.begin() + size))) << size;
   File damaged = file;
   damaged[file.size() - 1000] ^= 1;
   EXPECT_FALSE(machine.Load(damaged));

   // Another emulator : no AEMU hunk
   File foreign = file;
   const std::string aemu = "AEMU";
   auto it = std::search(foreign.begin(), foreign.end(), aemu.begin(), aemu.end());
   ASSERT_NE(it, foreign.end());
   *it = 'X';
   EXPECT_FALSE(machine.Load(foreign));

   Machine other_rom(2);
   EXPECT_FALSE(other_rom.Load(file));
   EXPECT_NE(other_rom.error.find("Kickstart"), std::string::npos);

   EXPECT_TRUE(machine.Save() == witness.Save());
}

// Nothing in the state may depend on what the memory of the host contained : power on is always the same
TEST(Snapshot, NothingUninitialised)
{
   const std::string path = MakeRom("amigacore_snapshot_init.rom", 1);
   MOCFramebuffer frame;
   HardwareInterface hardware;
   File files[2];
   for (int k = 0; k < 2; k++)
   {
      void* memory = ::operator new(sizeof(Motherboard));
      // volatile : these writes must not be optimised out
      volatile unsigned char* garbage = static_cast<unsigned char*>(memory);
      for (size_t i = 0; i < sizeof(Motherboard); i++)
         garbage[i] = k == 0 ? 0x00 : 0x55;
      Motherboard* motherboard = new (memory) Motherboard;
      EXPECT_TRUE(motherboard->Init(&frame, &hardware, nullptr, nullptr, path.c_str()));
      motherboard->PowerOn();
      for (int i = 0; i < 10000; i++)
         motherboard->Tick();
      std::string error;
      EXPECT_TRUE(Snapshot::Save(*motherboard, files[k], error)) << error;
      motherboard->~Motherboard();
      ::operator delete(memory);
   }
   std::filesystem::remove(path);
   EXPECT_TRUE(files[0] == files[1]);
}
