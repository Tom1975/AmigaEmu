// Noises of the disk drive : each one comes from the right signal, and stops

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <memory>
#include <vector>

#include "gtest/gtest.h"
#include "DiskDrive.h"
#include "DriveSound.h"
#include "SoundMixer.h"

namespace
{
   const double RATE = 44336.0;

   double Rms(DriveSound& sound, double seconds, double* peak = nullptr)
   {
      const int count = static_cast<int>(seconds * RATE);
      double sum = 0.0;
      for (int i = 0; i < count; i++)
      {
         const double x = sound.Next();
         sum += x * x;
         if (peak != nullptr)
            *peak = std::max(*peak, fabs(x));
      }
      return sqrt(sum / count);
   }

   Disk* NewDisk()
   {
      std::vector<unsigned char> adf(80 * 2 * 11 * 512);
      Disk* disk = new Disk;
      EXPECT_TRUE(disk->LoadADF(adf.data(), adf.size()));
      return disk;
   }

   class CountingDevice : public ISound
   {
   public:
      CountingDevice() : samples(882) { buffer.data_ = reinterpret_cast<char*>(samples.data()); buffer.buffer_length_ = 882 * 2; }
      virtual bool Init(int, int, int) { return true; }
      virtual void Reinit() {}
      virtual unsigned int GetMaxValue() { return 65535; }
      virtual unsigned int GetMinValue() { return 0; }
      virtual unsigned int GetSampleRate() { return 44100; }
      virtual unsigned int GetBitDepth() { return 16; }
      virtual unsigned int GetNbChannels() { return 2; }
      virtual void CheckBuffersStatus() {}
      virtual IWaveHDR* GetFreeBuffer() { return &buffer; }
      virtual void AddBufferToPlay(IWaveHDR*) { for (short s : samples) peak = std::max(peak, abs(s)); }
      std::vector<short> samples;
      IWaveHDR buffer;
      int peak = 0;
   };
}

TEST(DriveSound, SilentWhenIdle)
{
   DriveSound sound(RATE);
   EXPECT_EQ(Rms(sound, 0.5), 0.0);
}

// The motor follows its command, and becomes totally silent
TEST(DriveSound, Motor)
{
   DriveSound sound(RATE);
   DiskDrive drive;
   drive.SetSound(&sound);
   drive.Motor(true);
   const double start = Rms(sound, 0.03);
   Rms(sound, 0.6);
   const double running = Rms(sound, 0.4);
   EXPECT_GT(running, 0.005);
   EXPECT_LT(start, running / 2);
   drive.Motor(false);
   Rms(sound, 2.0);
   EXPECT_LT(Rms(sound, 0.2), 1e-6);

   // The reset line stops it too
   drive.Motor(true);
   Rms(sound, 0.5);
   drive.Reset();
   Rms(sound, 2.0);
   EXPECT_LT(Rms(sound, 0.2), 1e-6);
}

// One click for each step, even without disk
TEST(DriveSound, Step)
{
   DriveSound sound(RATE);
   DiskDrive drive;
   drive.SetSound(&sound);
   drive.Step();
   double peak = 0.0;
   EXPECT_GT(Rms(sound, 0.02, &peak), 0.01);
   EXPECT_LT(peak, 0.5);
   Rms(sound, 0.4);
   EXPECT_LT(Rms(sound, 0.1), 1e-6);

   // Whole seek, 3 ms for each track : no saturation
   peak = 0.0;
   for (int i = 0; i < 80; i++)
   {
      drive.Step();
      Rms(sound, 0.003, &peak);
   }
   EXPECT_LT(peak, 0.7);
}

TEST(DriveSound, InsertAndEject)
{
   DriveSound sound(RATE);
   DiskDrive drive;
   drive.SetSound(&sound);

   // Nothing to eject : no noise
   drive.Eject();
   EXPECT_EQ(Rms(sound, 0.3), 0.0);

   double peak = 0.0;
   drive.InsertDisk(NewDisk());
   EXPECT_GT(Rms(sound, 0.4, &peak), 0.01);
   Rms(sound, 1.0);
   EXPECT_LT(Rms(sound, 0.1), 1e-6);

   drive.Eject();
   EXPECT_GT(Rms(sound, 0.4, &peak), 0.01);
   EXPECT_LT(peak, 0.9);
}

// Another disk while one is in the drive : ejected, then inserted
TEST(DriveSound, SwapDisks)
{
   DriveSound sound(RATE);
   DiskDrive drive;
   drive.InsertDisk(NewDisk());
   drive.SetSound(&sound);          // After the first disk : no noise yet
   drive.InsertDisk(NewDisk());
   EXPECT_GT(Rms(sound, 0.40), 0.01);
   EXPECT_GT(Rms(sound, 0.45), 0.01);
   Rms(sound, 0.5);
   EXPECT_LT(Rms(sound, 0.1), 1e-6);
}

// A long seek does not stop while the pulses go on, and has no hole
TEST(DriveSound, LongSeek)
{
   DriveSound sound(RATE);
   for (int i = 0; i < 400; i++)
   {
      sound.Step();
      const double level = Rms(sound, 0.003);
      if (i > 2)
         ASSERT_GT(level, 0.02) << i;
   }
}

TEST(DriveSound, Volume)
{
   DriveSound full(RATE), half(RATE), off(RATE);
   half.SetVolume(50);
   off.SetVolume(0);
   full.Step();
   half.Step();
   off.Step();
   const double reference = Rms(full, 0.05);
   EXPECT_NEAR(Rms(half, 0.05), reference / 2, reference * 0.001);
   EXPECT_EQ(Rms(off, 0.05), 0.0);
}

// Mixed on the sound device, but not in the WAV file
TEST(DriveSound, DeviceOnly)
{
   const std::string path = (std::filesystem::temp_directory_path() / "amigacore_drive_sound_test.wav").string();
   CountingDevice device;
   {
      SoundMixer mixer;
      mixer.Init(&device);
      ASSERT_TRUE(mixer.StartWav(path));
      mixer.GetDriveSound(0)->Step();
      for (int i = 0; i < static_cast<int>(PAL_CCK_FREQUENCY / 5); i++)
         mixer.Tick(0, 0);
   }
   EXPECT_GT(device.peak, 300);

   FILE* f = fopen(path.c_str(), "rb");
   ASSERT_NE(f, nullptr);
   fseek(f, 44, SEEK_SET);
   int c, peak = 0;
   while ((c = fgetc(f)) != EOF)
      peak = std::max(peak, c);
   fclose(f);
   std::filesystem::remove(path);
   EXPECT_EQ(peak, 0);
}
