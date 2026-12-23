// Kickstart images : identification (RomInfo) and mapping at $F80000

#include <vector>

#include "gtest/gtest.h"
#include "RomInfo.h"
#include "TestEngineCpu.h"

namespace
{
   // Image with a valid checksum : version at offset 12, the last long but one compensates the sum
   std::vector<unsigned char> MakeRom(size_t size, unsigned int version, unsigned int revision)
   {
      std::vector<unsigned char> data(size, 0);
      data[0] = 0x11; data[1] = size == 512 * 1024 ? 0x14 : 0x11;
      data[12] = version >> 8; data[13] = version & 0xFF;
      data[14] = revision >> 8; data[15] = revision & 0xFF;
      for (size_t i = 0x100; i < size - 0x100; i++)
         data[i] = static_cast<unsigned char>(i * 13);
      unsigned long long sum = 0;
      for (size_t i = 0; i < size; i += 4)
      {
         sum += (static_cast<unsigned int>(data[i]) << 24) | (data[i + 1] << 16) | (data[i + 2] << 8) | data[i + 3];
         if (sum > 0xFFFFFFFFull) sum = (sum & 0xFFFFFFFFull) + 1;
      }
      const unsigned int fix = 0xFFFFFFFFu - static_cast<unsigned int>(sum);
      data[size - 24] = fix >> 24; data[size - 23] = (fix >> 16) & 0xFF; data[size - 22] = (fix >> 8) & 0xFF; data[size - 21] = fix & 0xFF;
      return data;
   }
}

TEST(Rom, Kickstart12)
{
   const RomInfo info = RomInfo::FromData(MakeRom(256 * 1024, 33, 180));
   ASSERT_TRUE(info.valid);
   EXPECT_EQ(info.version, 33u);
   EXPECT_EQ(info.revision, 180u);
   EXPECT_TRUE(info.checksum_ok);
   EXPECT_EQ(info.Description(), "Kickstart 1.2 (33.180), 256 KB");
}

TEST(Rom, BadChecksum)
{
   std::vector<unsigned char> data = MakeRom(512 * 1024, 37, 175);
   data[0x1000] ^= 1;
   const RomInfo info = RomInfo::FromData(data);
   ASSERT_TRUE(info.valid);
   EXPECT_FALSE(info.checksum_ok);
   EXPECT_EQ(info.Description(), "Kickstart 2.04 (37.175), 512 KB, bad checksum");
}

TEST(Rom, Invalid)
{
   EXPECT_FALSE(RomInfo::FromData(std::vector<unsigned char>(100 * 1024)).valid);
   std::vector<unsigned char> encrypted(256 * 1024 + 11, 0);
   memcpy(encrypted.data(), "AMIROMTYPE1", 11);
   const RomInfo info = RomInfo::FromData(encrypted);
   EXPECT_FALSE(info.valid);
   EXPECT_NE(info.error.find("Encrypted"), std::string::npos);
}

// A 512 KB ROM (Kickstart 2.x and later) is seen in full, from $F80000 included
TEST(Rom, Mapping512K)
{
   TestEngineCpu engine;
   unsigned char* rom = engine.GetMotherboard()->GetRom();
   rom[0] = 0x11; rom[1] = 0x14;
   rom[0x40000] = 0xAB; rom[0x40001] = 0xCD;
   Bus* bus = engine.GetMotherboard()->GetBus();
   EXPECT_EQ(bus->Read16(0xF80000), 0x1114);
   EXPECT_EQ(bus->Read16(0xFC0000), 0xABCD);
}

// Slow RAM up to 1.5 MB : $C00000 - $D7FFFF
TEST(Memory, SlowRam_1536K)
{
   TestEngineCpu engine;
   Bus* bus = engine.GetMotherboard()->GetBus();
   bus->SetSlowRamSize(1536 * 1024);
   bus->Write16(0xD7FFFE, 0x1234);
   EXPECT_EQ(bus->Read16(0xD7FFFE), 0x1234);
   EXPECT_EQ(bus->GetSlowRam()[0x17FFFE], 0x12);
   EXPECT_EQ(bus->SlowRamPtr(0xD80000), nullptr);
}

// 512 KB file made of a 256 KB ROM twice (common for Kickstart 1.x dumps)
TEST(Rom, DoubledImage)
{
   std::vector<unsigned char> data = MakeRom(256 * 1024, 34, 5);
   data.insert(data.end(), data.begin(), data.end());
   const RomInfo info = RomInfo::FromData(data);
   ASSERT_TRUE(info.valid);
   EXPECT_TRUE(info.doubled);
   EXPECT_TRUE(info.checksum_ok);
   EXPECT_EQ(info.Description(), "Kickstart 1.3 (34.5), 256 KB (image doubled)");
}
