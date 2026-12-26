#include "SoundMixer.h"

#include <cstdint>
#include <cstring>

SoundMixer::SoundMixer() : sound_(nullptr), speed_(100), active_(false),
   drive_sound_{ DriveSound(AnalogStage::GetOutputRate() / DRIVE_DECIMATION), DriveSound(AnalogStage::GetOutputRate() / DRIVE_DECIMATION) },
   drive_count_(0), drive_level_(0.0f),
   device_resampler_(AnalogStage::GetOutputRate(), WAV_RATE),
   wav_resampler_(AnalogStage::GetOutputRate(), WAV_RATE),
   current_buffer_(nullptr), current_index_(0),
   wav_file_(nullptr), wav_samples_(0)
{
   device_output_ = [this](short left, short right) { PlaySample(left, right); };
   wav_output_ = [this](short left, short right)
   {
      const unsigned char data[4] = {
         static_cast<unsigned char>(left & 0xFF), static_cast<unsigned char>((left >> 8) & 0xFF),
         static_cast<unsigned char>(right & 0xFF), static_cast<unsigned char>((right >> 8) & 0xFF) };
      fwrite(data, 1, sizeof(data), wav_file_);
      wav_samples_++;
   };
}

SoundMixer::~SoundMixer()
{
   StopWav();
}

void SoundMixer::Init(ISound* sound)
{
   sound_ = sound;
   current_buffer_ = nullptr;
   current_index_ = 0;
   SetSpeed(speed_);
}

void SoundMixer::Reset()
{
   // The filters are not reset : the capacitors of the board do not know about the reset line
   analog_.SetLedFilter(false);
}

void SoundMixer::SetSpeed(int percent)
{
   speed_ = percent;
   if (sound_ != nullptr && speed_ != 0)
      device_resampler_.SetOutputRate(sound_->GetSampleRate() * 100.0 / speed_);
   UpdateActive();
}

double SoundMixer::RateAdjust(double queued, double target)
{
   double error = (target - queued) / target;
   if (error > 1.0) error = 1.0;
   if (error < -1.0) error = -1.0;
   return 1.0 + 0.005 * error;
}

void SoundMixer::AddFiltered()
{
   if (sound_ != nullptr && speed_ != 0)
   {
      if (--drive_count_ <= 0)
      {
         drive_count_ = DRIVE_DECIMATION;
         drive_level_ = drive_sound_[0].Next() + drive_sound_[1].Next();
      }
      device_resampler_.Push(analog_.GetLeft() + drive_level_, analog_.GetRight() + drive_level_, device_output_);
   }
   if (wav_file_ != nullptr)
      wav_resampler_.Push(analog_.GetLeft(), analog_.GetRight(), wav_output_);
}

void SoundMixer::PlaySample(short left, short right)
{
   if (current_buffer_ == nullptr)
   {
      current_buffer_ = sound_->GetFreeBuffer();
      current_index_ = 0;
      // The device is full, or there is no device : this sample is lost
      if (current_buffer_ == nullptr)
         return;
   }

   short* data = reinterpret_cast<short*>(current_buffer_->data_);
   data[current_index_++] = left;
   data[current_index_++] = right;

   if ((current_index_ + 2) * static_cast<int>(sizeof(short)) > current_buffer_->buffer_length_)
   {
      sound_->AddBufferToPlay(current_buffer_);
      current_buffer_ = nullptr;

      const int queued = sound_->GetQueuedBuffers();
      if (queued >= 0)
         device_resampler_.SetAdjust(RateAdjust(queued, sound_->GetTargetBuffers()));
   }
}

////////////////////////////////////////////////////////////
// WAV file
static void Put(unsigned char* header, int offset, uint32_t value, int size)
{
   for (int i = 0; i < size; i++)
      header[offset + i] = static_cast<unsigned char>((value >> (8 * i)) & 0xFF);
}

void SoundMixer::WriteWavHeader()
{
   const uint32_t data_size = wav_samples_ * 4;
   unsigned char header[44] = {};
   memcpy(&header[0], "RIFF", 4);
   Put(header, 4, data_size + 36, 4);
   memcpy(&header[8], "WAVEfmt ", 8);
   Put(header, 16, 16, 4);             // Size of the format
   Put(header, 20, 1, 2);              // PCM
   Put(header, 22, 2, 2);              // Stereo
   Put(header, 24, WAV_RATE, 4);
   Put(header, 28, WAV_RATE * 4, 4);
   Put(header, 32, 4, 2);
   Put(header, 34, 16, 2);             // Bits
   memcpy(&header[36], "data", 4);
   Put(header, 40, data_size, 4);
   fseek(wav_file_, 0, SEEK_SET);
   fwrite(header, 1, sizeof(header), wav_file_);
}

bool SoundMixer::StartWav(const std::string& path)
{
   StopWav();
   wav_file_ = fopen(path.c_str(), "wb");
   if (wav_file_ == nullptr)
      return false;
   wav_samples_ = 0;
   wav_resampler_.Reset();
   WriteWavHeader();
   UpdateActive();
   return true;
}

void SoundMixer::StopWav()
{
   if (wav_file_ == nullptr)
      return;
   WriteWavHeader();
   fclose(wav_file_);
   wav_file_ = nullptr;
   UpdateActive();
}
