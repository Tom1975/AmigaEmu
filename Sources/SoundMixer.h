#pragma once

/*
 * (C) Copyright 2017 Thomas GUILLEMIN
 *
 * Audio output : from the DACs of Paula to the sound device (and / or a WAV file).
 */
#include <cstdio>
#include <functional>
#include <string>

#include "AudioOutput.h"
#include "DriveSound.h"
#include "ISound.h"

class SoundMixer
{
public:
   static const int WAV_RATE = 44100;

   SoundMixer();
   virtual ~SoundMixer();

   // sound : output device (nullptr : none)
   void Init(ISound* sound);
   void Reset();

   // Every color clock : sum of the DACs on each side
   void Tick(int left, int right)
   {
      if (active_ && analog_.Push(left, right))
         AddFiltered();
   }

   // Low pass filter driven by the power led
   void SetLedFilter(bool on) { analog_.SetLedFilter(on); }
   bool GetLedFilter() const { return analog_.GetLedFilter(); }

   // Noises of the disk drives (df0, df1) : played on the device, not recorded (the WAV file is the audio output of
   // the Amiga)
   static const int DRIVES = 2;
   DriveSound* GetDriveSound(int drive) { return &drive_sound_[drive]; }
   void SetDriveVolume(int percent) { for (DriveSound& sound : drive_sound_) sound.SetVolume(percent); }

   // Emulation speed in %. The sound is played at the same speed (so is its pitch, like a tape).
   // 0 (unlimited) : no sound on the device.
   void SetSpeed(int percent);

   // Record to a WAV file (44.1 kHz, 16 bits, stereo). One emulated second is one second in the file,
   // at any speed.
   bool StartWav(const std::string& path);
   void StopWav();
   bool IsRecording() const { return wav_file_ != nullptr; }

   // Sample rate correction for this fill level of the device queue (in buffers) : the emulation and the
   // sound card do not have the same clock. +/- 0.5 % at most, which cannot be heard.
   static double RateAdjust(double queued, double target);

private:
   void AddFiltered();
   void UpdateActive() { active_ = (wav_file_ != nullptr) || (sound_ != nullptr && speed_ != 0); }
   void PlaySample(short left, short right);
   void WriteWavHeader();

   ISound* sound_;
   int speed_;
   bool active_;

   // The drive needs less samples than the analog stage. Each one is held : the images are removed by the resampler
   static const int DRIVE_DECIMATION = 10;
   DriveSound drive_sound_[DRIVES];
   int drive_count_;
   float drive_level_;

   AnalogStage analog_;
   Resampler device_resampler_;
   Resampler wav_resampler_;
   Resampler::Output device_output_;
   Resampler::Output wav_output_;

   // Buffer being filled
   IWaveHDR* current_buffer_;
   int current_index_;

   // Record
   FILE* wav_file_;
   unsigned int wav_samples_;
};
