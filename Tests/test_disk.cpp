// ADF -> MFM track encoding.
// Decodes the generated bitstream the same way trackdisk.device does, and checks
// every AmigaDOS sector field (sync, info, checksums, data).

#include <cstdint>
#include <vector>

#include "gtest/gtest.h"
#include "Disk.h"
#include "TestEngineCpu.h"

namespace
{
   const size_t kAdfSize = 80 * 2 * 11 * 512;

   // Read 32 MFM bits starting at bit 'pos' of a bitstream (1 bit per byte)
   uint32_t ReadMfmLong(const Track& track, size_t pos)
   {
      uint32_t value = 0;
      for (size_t i = 0; i < 32; i++)
      {
         value = (value << 1) | (track.bitstream_[(pos + i) % track.size_] & 1);
      }
      return value;
   }

   uint16_t ReadMfmWord(const Track& track, size_t pos)
   {
      return static_cast<uint16_t>(ReadMfmLong(track, pos) >> 16);
   }

   uint32_t DecodeOddEven(uint32_t odd, uint32_t even)
   {
      return ((odd & 0x55555555) << 1) | (even & 0x55555555);
   }

   // Find each sector start (bit position just after the 0x4489 0x4489 sync)
   std::vector<size_t> FindSectors(const Track& track)
   {
      std::vector<size_t> sectors;
      for (size_t pos = 0; pos + 32 < track.size_; pos++)
      {
         if (ReadMfmLong(track, pos) == 0x44894489)
         {
            sectors.push_back(pos + 32);
            pos += 32;
         }
      }
      return sectors;
   }

   unsigned char PatternByte(size_t offset)
   {
      return static_cast<unsigned char>((offset * 7) ^ (offset >> 9));
   }
}

TEST(Disk, ADF_MFM_Encoding)
{
   std::vector<unsigned char> adf(kAdfSize);
   for (size_t i = 0; i < adf.size(); i++)
      adf[i] = PatternByte(i);

   Disk disk;
   ASSERT_TRUE(disk.LoadADF(adf.data(), adf.size()));
   ASSERT_EQ(disk.nb_sides_, 2u);

   // Track 0 (cylinder 0, head 0) and track 81 (cylinder 40, head 1)
   const struct { unsigned int cylinder; unsigned int head; } cases[] = { {0, 0}, {40, 1} };
   for (const auto& c : cases)
   {
      const unsigned int track_number = c.cylinder * 2 + c.head;
      const Track& track = disk.side_[c.head].track_[c.cylinder];
      ASSERT_NE(track.bitstream_, nullptr);

      std::vector<size_t> sectors = FindSectors(track);
      ASSERT_EQ(sectors.size(), 11u) << "track " << track_number;

      for (size_t s = 0; s < sectors.size(); s++)
      {
         size_t p = sectors[s];

         // Info : format 0xFF, track, sector, sectors until gap
         const uint32_t info = DecodeOddEven(ReadMfmLong(track, p), ReadMfmLong(track, p + 32));
         EXPECT_EQ(info >> 24, 0xFFu);
         EXPECT_EQ((info >> 16) & 0xFF, track_number);
         const unsigned int sector = (info >> 8) & 0xFF;
         EXPECT_EQ(sector, s);
         EXPECT_EQ(info & 0xFF, 11 - s);

         // Header checksum : XOR of the 10 MFM longs of info + label
         uint32_t header_sum = 0;
         for (size_t i = 0; i < 10; i++)
            header_sum ^= ReadMfmLong(track, p + i * 32);
         header_sum &= 0x55555555;
         const uint32_t header_check = DecodeOddEven(ReadMfmLong(track, p + 10 * 32), ReadMfmLong(track, p + 11 * 32));
         EXPECT_EQ(header_check, header_sum) << "header checksum, track " << track_number << " sector " << s;

         // Data : 128 odd longs then 128 even longs
         const size_t data_pos = p + 14 * 32;
         uint32_t data_sum = 0;
         for (size_t i = 0; i < 256; i++)
            data_sum ^= ReadMfmLong(track, data_pos + i * 32);
         data_sum &= 0x55555555;
         const uint32_t data_check = DecodeOddEven(ReadMfmLong(track, p + 12 * 32), ReadMfmLong(track, p + 13 * 32));
         EXPECT_EQ(data_check, data_sum) << "data checksum, track " << track_number << " sector " << s;

         const size_t adf_offset = (track_number * 11 + sector) * 512;
         for (size_t i = 0; i < 128; i++)
         {
            const uint32_t value = DecodeOddEven(ReadMfmLong(track, data_pos + i * 32), ReadMfmLong(track, data_pos + (128 + i) * 32));
            for (size_t b = 0; b < 4; b++)
            {
               ASSERT_EQ((value >> (24 - b * 8)) & 0xFF, PatternByte(adf_offset + i * 4 + b))
                  << "track " << track_number << " sector " << s << " byte " << i * 4 + b;
            }
         }

         // MFM rule : no two consecutive 1 bits after the sync
         for (size_t i = p; i < data_pos + 256 * 32; i++)
         {
            ASSERT_FALSE(track.bitstream_[i % track.size_] && track.bitstream_[(i + 1) % track.size_])
               << "MFM violation at bit " << i;
         }
      }
   }
}

// The disk turns while the motor is on, even when nothing is read : one index pulse per turn (300 rpm), latched by CIA-B
TEST(Disk, IndexPulse)
{
   TestEngineCpu engine;
   const unsigned char loop[] = { 0x60, 0xFE };     // BRA.S *
   engine.RunOpcode(loop, sizeof(loop), 1);
   Motherboard* motherboard = engine.GetMotherboard();
   std::vector<unsigned char> adf(kAdfSize);
   Disk* disk = new Disk;
   ASSERT_TRUE(disk->LoadADF(adf.data(), adf.size()));
   motherboard->GetDiskController()->GetDiskDrive(0)->InsertDisk(disk);
   CIA8520* cia = motherboard->GetCiaB();

   auto cck_until_index = [&]() -> int
   {
      for (int i = 0; i < 1500000; i++)
      {
         motherboard->Tick();
         if ((i & 63) == 0 && (cia->In(0xD) & 0x10)) return i;
      }
      return -1;
   };
   cia->Out(3, 0xFF);        // Port B in output
   cia->Out(1, 0xFF);        // Motor off, nothing selected
   ASSERT_EQ(cck_until_index(), -1);

   cia->Out(1, 0x7F);        // Motor on
   cia->Out(1, 0x77);        // DF0 selected
   ASSERT_NE(cck_until_index(), -1);
   for (int turn = 0; turn < 3; turn++)
   {
      // 200 ms = 709379 CCK
      const int duration = cck_until_index();
      ASSERT_GT(duration, 709379 * 97 / 100);
      ASSERT_LT(duration, 709379 * 103 / 100);
   }
}

// Disk DMA write (DSKLEN bit 14) : the words in memory are written under the head, then read back with
// a DMA read synchronised on $4489
TEST(Disk, DmaWriteThenRead)
{
   TestEngineCpu engine;
   const unsigned char loop[] = { 0x60, 0xFE };     // BRA.S *
   engine.RunOpcode(loop, sizeof(loop), 1);
   Motherboard* motherboard = engine.GetMotherboard();
   std::vector<unsigned char> adf(kAdfSize);
   Disk* disk = new Disk;
   ASSERT_TRUE(disk->LoadADF(adf.data(), adf.size()));
   motherboard->GetDiskController()->GetDiskDrive(0)->InsertDisk(disk);
   CIA8520* cia = motherboard->GetCiaB();
   cia->Out(3, 0xFF);
   cia->Out(1, 0x7F);        // Motor on
   cia->Out(1, 0x77);        // DF0 selected

   // A whole track (6400 words) : a gap, the sync, a pattern, a gap
   unsigned char* ram = engine.GetRam();
   const unsigned int SOURCE = 0x10000, DEST = 0x20000, WORDS = 6400;
   for (unsigned int i = 0; i < WORDS; i++)
   {
      const unsigned short w = (i < 8 || i > 64) ? 0xAAAA : (i == 8) ? 0x4489 : static_cast<unsigned short>(0x1234 + i * 0x0101);
      ram[SOURCE + i * 2] = w >> 8;
      ram[SOURCE + i * 2 + 1] = w & 0xFF;
   }
   auto run_dma = [&]()
   {
      for (int i = 0; i < 1500000; i++)
      {
         motherboard->Tick();
         if ((i & 63) == 0 && (motherboard->GetPaula()->GetIntReqR() & 0x2)) return true;
      }
      return false;
   };
   Bus* bus = motherboard->GetBus();
   bus->SetRGA(0x96, 0x8210);                    // DMAEN | DSKEN
   bus->SetRGA(0x9E, 0x7F00);                    // ADKCON : clear
   bus->SetRGA(0x9E, 0x9100);                    // MFM, no word sync
   bus->SetRGA(0x20, SOURCE >> 16);
   bus->SetRGA(0x22, SOURCE & 0xFFFF);
   bus->SetRGA(0x24, 0xC000 | WORDS);
   bus->SetRGA(0x24, 0xC000 | WORDS);
   ASSERT_TRUE(run_dma());
   bus->SetRGA(0x24, 0x4000);
   bus->SetRGA(0x9C, 0x0002);

   bus->SetRGA(0x9E, 0x9500);                    // MFM, word sync
   bus->SetRGA(0x7E, 0x4489);
   bus->SetRGA(0x20, DEST >> 16);
   bus->SetRGA(0x22, DEST & 0xFFFF);
   bus->SetRGA(0x24, 0x8000 | 8);
   bus->SetRGA(0x24, 0x8000 | 8);
   ASSERT_TRUE(run_dma());
   for (unsigned int i = 0; i < 8; i++)
   {
      const unsigned short w = static_cast<unsigned short>((ram[DEST + i * 2] << 8) | ram[DEST + i * 2 + 1]);
      EXPECT_EQ(w, static_cast<unsigned short>(0x1234 + (i + 9) * 0x0101)) << i;
   }
}
