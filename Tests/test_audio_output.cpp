// Analog output stage, resampling, and connection to the sound device / WAV file.
// The expected filter response is computed from the components of the A500 schematics.

#include <cmath>
#include <algorithm>
#include <complex>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

#include "gtest/gtest.h"
#include "AudioOutput.h"
#include "SoundMixer.h"
#include "TestEngineCpu.h"

namespace
{
   const double PI = 3.14159265358979323846;
   typedef std::complex<double> Complex;

   // Theoretical gain of the circuit
   double CircuitGain(double frequency, bool led)
   {
      const Complex s(0.0, 2.0 * PI * frequency);
      Complex h = 1.0 / (1.0 + s * 360.0 * 0.1e-6);
      h *= s * 1390.0 * 22.33e-6 / (1.0 + s * 1390.0 * 22.33e-6);
      if (led)
      {
         const double r = 10e3, c1 = 6.8e-9, c2 = 3.9e-9;
         h *= 1.0 / (1.0 + s * c2 * (r + r) + s * s * r * r * c1 * c2);
      }
      return std::abs(h);
   }

   // Amplitude of one frequency in a signal (correlation on a whole number of periods, about)
   double Amplitude(const std::vector<double>& x, double frequency, double rate)
   {
      Complex sum = 0.0;
      double weight = 0.0;
      for (size_t i = 0; i < x.size(); i++)
      {
         const double w = 0.5 - 0.5 * cos(2.0 * PI * i / x.size());
         sum += w * x[i] * std::polar(1.0, -2.0 * PI * frequency * i / rate);
         weight += w;
      }
      return 2.0 * std::abs(sum) / weight;
   }

   double ToDb(double gain) { return 20.0 * log10(gain); }

   // Sound device : keeps everything
   class FakeSound : public ISound
   {
   public:
      FakeSound() : samples(882 / 2 * 2)
      {
         buffer.data_ = reinterpret_cast<char*>(samples.data());
         buffer.buffer_length_ = static_cast<int>(samples.size() * sizeof(short));
      }
      virtual bool Init(int, int, int) { return true; }
      virtual void Reinit() {}
      virtual unsigned int GetMaxValue() { return 65535; }
      virtual unsigned int GetMinValue() { return 0; }
      virtual unsigned int GetSampleRate() { return 44100; }
      virtual unsigned int GetBitDepth() { return 16; }
      virtual unsigned int GetNbChannels() { return 2; }
      virtual void CheckBuffersStatus() {}
      virtual IWaveHDR* GetFreeBuffer() { return full ? nullptr : &buffer; }
      virtual void AddBufferToPlay(IWaveHDR*)
      {
         for (size_t i = 0; i < samples.size(); i += 2)
            left.push_back(samples[i]);
      }
      virtual int GetQueuedBuffers() { return queued; }

      std::vector<short> samples;
      IWaveHDR buffer;
      std::vector<double> left;
      int queued = -1;
      bool full = false;
   };

   std::string TempFile(const char* name) { return (std::filesystem::temp_directory_path() / name).string(); }
}

// Frequency response of the filters = the one of the circuit (+/- 0.2 dB), up to 15 kHz
TEST(AudioOutput, AnalogResponse)
{
   const double frequencies[] = { 5, 50, 440, 1000, 3091, 4421, 8000, 15000 };
   for (int led = 0; led < 2; led++)
   {
      for (double frequency : frequencies)
      {
         AnalogStage stage;
         stage.SetLedFilter(led == 1);
         std::vector<double> out;
         const double duration = frequency < 20 ? 3.0 : 0.25;
         const long count = static_cast<long>(duration * PAL_CCK_FREQUENCY);
         for (long i = 0; i < count; i++)
         {
            // Quantized input, +/- 200
            const int value = static_cast<int>(lrint(200.0 * sin(2.0 * PI * frequency * i / PAL_CCK_FREQUENCY)));
            if (stage.Push(value, 0) && i > count / 3)
               out.push_back(stage.GetLeft());
         }
         const double gain = Amplitude(out, frequency, AnalogStage::GetOutputRate()) / (200.0 / 256.0);
         EXPECT_NEAR(ToDb(gain), ToDb(CircuitGain(frequency, led == 1)), 0.2) << frequency << " Hz, led " << led;
      }
   }
}

// A constant level does not go through the capacitors
TEST(AudioOutput, NoDc)
{
   AnalogStage stage;
   for (long i = 0; i < 2 * PAL_CCK_FREQUENCY; i++)
      stage.Push(100, -100);
   EXPECT_NEAR(stage.GetLeft(), 0.0, 1e-4);
   EXPECT_NEAR(stage.GetRight(), 0.0, 1e-4);
}

// In the audio range : gain 1. Above : nothing comes back as an alias
TEST(AudioOutput, Resampler)
{
   const double rate = AnalogStage::GetOutputRate();
   const double frequencies[] = { 100, 1000, 10000, 18000, 30000, 43100, 55420, 88000 };
   for (double frequency : frequencies)
   {
      Resampler resampler(rate, 44100);
      std::vector<double> out;
      const Resampler::Output output = [&out](short left, short) { out.push_back(left / 32000.0); };
      for (int i = 0; i < static_cast<int>(rate / 4); i++)
      {
         const float value = static_cast<float>(0.9 * sin(2.0 * PI * frequency * i / rate));
         resampler.Push(value, -value, output);
      }
      ASSERT_NEAR(static_cast<double>(out.size()), 44100 / 4.0, 2.0);
      out.erase(out.begin(), out.begin() + 100);
      if (frequency < 20000)
      {
         EXPECT_NEAR(Amplitude(out, frequency, 44100), 0.9, 0.01) << frequency;
      }
      else
      {
         double peak = 0.0;
         for (double x : out)
            peak = std::max(peak, fabs(x));
         EXPECT_LT(peak, 0.002) << frequency;
      }
   }
}

// WAV : valid header, one second for one emulated second, right frequency, and no spurious tone
TEST(AudioOutput, Wav_FromTheMachine)
{
   const std::string path = TempFile("amigacore_audio_test.wav");
   {
      TestEngineCpu engine;
      memset(engine.GetRam(), 0, 512 * 1024);
      const unsigned char loop[] = { 0x60, 0xFE };
      engine.RunOpcode(loop, sizeof(loop), 1);
      for (int i = 0; i < 32; i++)
         engine.GetRam()[0x10000 + i] = static_cast<unsigned char>(static_cast<int>(lrint(120.0 * sin(2.0 * PI * i / 32))));

      Bus* bus = engine.GetBus();
      bus->SetRGA(0xA0, 1);
      bus->SetRGA(0xA2, 0);
      bus->SetRGA(0xA4, 16);
      bus->SetRGA(0xA6, 252);          // 3546895 / 252 / 32 = 439.8 Hz
      bus->SetRGA(0xA8, 32);
      bus->SetRGA(0x96, 0x8201);
      ASSERT_TRUE(engine.GetMotherboard()->GetSoundMixer()->StartWav(path));
      for (int i = 0; i < static_cast<int>(PAL_CCK_FREQUENCY / 2); i++)
         engine.GetMotherboard()->Tick();
      engine.GetMotherboard()->GetSoundMixer()->StopWav();
   }

   std::vector<unsigned char> file(std::filesystem::file_size(path));
   FILE* f = fopen(path.c_str(), "rb");
   ASSERT_NE(f, nullptr);
   ASSERT_EQ(fread(file.data(), 1, file.size(), f), file.size());
   fclose(f);
   std::filesystem::remove(path);

   auto get32 = [&file](int offset) { return file[offset] | (file[offset + 1] << 8) | (file[offset + 2] << 16) | (file[offset + 3] << 24); };
   ASSERT_GT(file.size(), 44u);
   EXPECT_EQ(memcmp(&file[0], "RIFF", 4), 0);
   EXPECT_EQ(get32(24), 44100);
   EXPECT_EQ(get32(40), static_cast<int>(file.size() - 44));
   EXPECT_NEAR(get32(40) / 4.0, 22050.0, 2.0);

   std::vector<double> left, right;
   for (size_t i = 44 + 4 * 11025; i + 3 < file.size(); i += 4)
   {
      left.push_back(static_cast<short>(file[i] | (file[i + 1] << 8)) / 32000.0);
      right.push_back(static_cast<short>(file[i + 2] | (file[i + 3] << 8)) / 32000.0);
   }
   const double frequency = PAL_CCK_FREQUENCY / 252 / 32;
   // Sample +/- 120, volume 32 / 64, one channel out of two on this side
   const double expected = 120.0 / 256.0 * 0.5 * CircuitGain(frequency, false);
   EXPECT_NEAR(Amplitude(left, frequency, 44100), expected, expected * 0.02);
   for (double x : right)
      ASSERT_NEAR(x, 0.0, 1e-4);

   // Everything else is the harmonics of the 32 steps (13.6 and 14.5 kHz)
   double power = 0.0;
   for (double x : left)
      power += x * x;
   power /= left.size();
   const double steps = pow(Amplitude(left, 31 * frequency, 44100), 2) / 2 + pow(Amplitude(left, 33 * frequency, 44100), 2) / 2;
   const double noise = power - expected * expected / 2 - steps;
   EXPECT_LT(noise, power * 0.02);
}

// The device gets a continuous stream. At another speed, the pitch follows
TEST(AudioOutput, Device_Speed)
{
   const int speeds[] = { 25, 50, 100, 200 };
   for (int speed : speeds)
   {
      FakeSound sound;
      SoundMixer mixer;
      mixer.Init(&sound);
      mixer.SetSpeed(speed);
      const int count = static_cast<int>(PAL_CCK_FREQUENCY / 2);
      for (int i = 0; i < count; i++)
      {
         const int value = static_cast<int>(lrint(200.0 * sin(2.0 * PI * 1000.0 * i / PAL_CCK_FREQUENCY)));
         mixer.Tick(value, value);
      }
      EXPECT_NEAR(static_cast<double>(sound.left.size()), 22050.0 * 100 / speed, 442.0) << speed;
      std::vector<double> x(sound.left.begin() + sound.left.size() / 4, sound.left.end());
      const double expected = 200.0 / 256.0 * CircuitGain(1000, false) * 32000.0;
      EXPECT_NEAR(Amplitude(x, 1000.0 * speed / 100, 44100), expected, expected * 0.02) << speed;
   }
}

// Unlimited speed : nothing is sent to the device. Full device : samples are lost, without damage
TEST(AudioOutput, Device_UnlimitedAndFull)
{
   FakeSound sound;
   SoundMixer mixer;
   mixer.Init(&sound);
   mixer.SetSpeed(0);
   for (int i = 0; i < 1000000; i++)
      mixer.Tick(100, 100);
   EXPECT_TRUE(sound.left.empty());

   mixer.SetSpeed(100);
   sound.full = true;
   for (int i = 0; i < 1000000; i++)
      mixer.Tick(100, 100);
   EXPECT_TRUE(sound.left.empty());
   sound.full = false;
   for (int i = 0; i < 1000000; i++)
      mixer.Tick(100, 100);
   EXPECT_FALSE(sound.left.empty());
}

// The rate correction is small, and keeps the queue full when the sound card is 0.2 % too fast or too slow
TEST(AudioOutput, RateAdjust)
{
   EXPECT_DOUBLE_EQ(SoundMixer::RateAdjust(8, 8), 1.0);
   EXPECT_DOUBLE_EQ(SoundMixer::RateAdjust(0, 8), 1.005);
   EXPECT_DOUBLE_EQ(SoundMixer::RateAdjust(100, 8), 0.995);

   const double drifts[] = { 0.998, 1.002 };
   for (double drift : drifts)
   {
      double queued = 8;
      for (int i = 0; i < 100000; i++)
      {
         queued += SoundMixer::RateAdjust(queued, 8) - drift;
         ASSERT_GT(queued, 4.0);
         ASSERT_LT(queued, 12.0);
      }
   }
}
