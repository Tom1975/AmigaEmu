#include "DriveSound.h"

#include <cmath>

#include "DriveSamples.inc"

namespace
{
   const double SAMPLES_RATE = 44100.0;
   const int NB_SEEKS = sizeof(SEEKS) / sizeof(SEEKS[0]);
   const int MOTOR_SIZE = sizeof(MOTOR) / sizeof(MOTOR[0]);

   const double FADE_TIME = 0.0015;       // From one recording of the head to another
   const double EJECT_TIME = 0.45;        // Before the next disk goes in
}

DriveSound::DriveSound(double sample_rate) : ratio_(SAMPLES_RATE / sample_rate), volume_(100), motor_(false), insert_(false),
   eject_(false), step_(false), spin_(0.0), motor_position_(0.0), seek_(0), seek_left_(0.0)
{
   spin_up_ = 1.0 - exp(-1.0 / (0.12 * sample_rate));
   spin_down_ = 1.0 - exp(-1.0 / (0.20 * sample_rate));
}

void DriveSound::SetVolume(int percent)
{
   volume_ = percent < 0 ? 0 : percent > 100 ? 100 : percent;
}

void DriveSound::Play(Voice& voice, const short* data, int size, double position, bool fade_in)
{
   voice.data = data;
   voice.size = size;
   voice.position = position;
   voice.gain = fade_in ? 0.0 : 1.0;
   voice.fade = fade_in ? ratio_ / (FADE_TIME * SAMPLES_RATE) : 0.0;
}

double DriveSound::Read(Voice& voice)
{
   if (voice.data == nullptr)
      return 0.0;
   double out = 0.0;
   if (voice.position >= 0.0)
   {
      const int index = static_cast<int>(voice.position);
      if (index + 1 >= voice.size)
      {
         voice.data = nullptr;
         return 0.0;
      }
      const double part = voice.position - index;
      out = (voice.data[index] * (1.0 - part) + voice.data[index + 1] * part) * voice.gain;
   }
   voice.position += ratio_;
   voice.gain += voice.fade;
   if (voice.gain >= 1.0)
   {
      voice.gain = 1.0;
      voice.fade = 0.0;
   }
   else if (voice.gain <= 0.0 && voice.fade < 0.0)
   {
      voice.data = nullptr;
   }
   return out;
}

void DriveSound::StepHead()
{
   if (seek_left_ <= 0.0)
   {
      // The head was still : start of a seek, not always the same one
      seek_ = (seek_ + 1) % NB_SEEKS;
      head_old_ = head_;
      head_old_.fade = -ratio_ / (FADE_TIME * SAMPLES_RATE);
      Play(head_, SEEKS[seek_].data, SEEKS[seek_].size, 0.0);
   }
   // A bit more than the time between two steps
   seek_left_ = SEEKS[seek_].period * 1.3;
}

double DriveSound::Head()
{
   if (seek_left_ > 0.0)
   {
      if (head_.position >= SEEKS[seek_].loop_end)
         head_.position -= SEEKS[seek_].loop_end - SEEKS[seek_].loop_start;
      seek_left_ -= ratio_;
      if (seek_left_ <= 0.0)
      {
         // Last step
         head_old_ = head_;
         head_old_.fade = -ratio_ / (FADE_TIME * SAMPLES_RATE);
         Play(head_, SEEKS[seek_].data, SEEKS[seek_].size, SEEKS[seek_].tail, true);
      }
   }
   return Read(head_) + Read(head_old_);
}

float DriveSound::Next()
{
   // Events. Several ones of the same kind since the last sample (no sound at the maximum speed) : only one noise
   if (eject_.exchange(false))
      Play(eject_voice_, EJECT, sizeof(EJECT) / sizeof(short), 0.0);
   if (insert_.exchange(false))
   {
      // Another disk is going out : after it
      const bool wait = eject_voice_.data != nullptr;
      Play(insert_voice_, INSERT, sizeof(INSERT) / sizeof(short), wait ? eject_voice_.position - EJECT_TIME * SAMPLES_RATE : 0.0);
   }
   if (step_)
   {
      step_ = false;
      StepHead();
   }

   double out = Head() + Read(insert_voice_) + Read(eject_voice_);

   const bool motor = motor_;
   spin_ += ((motor ? 1.0 : 0.0) - spin_) * (motor ? spin_up_ : spin_down_);
   if (!motor && spin_ < 1e-3)
      spin_ = 0.0;
   if (spin_ > 0.0)
   {
      const int index = static_cast<int>(motor_position_);
      const int next = index + 1 < MOTOR_SIZE ? index + 1 : 0;
      const double part = motor_position_ - index;
      out += (MOTOR[index] * (1.0 - part) + MOTOR[next] * part) * spin_ * spin_;
      motor_position_ += ratio_ * (0.3 + 0.7 * spin_);
      if (motor_position_ >= MOTOR_SIZE)
         motor_position_ -= MOTOR_SIZE;
   }

   return static_cast<float>(out * volume_ * (0.01 / 32768.0));
}
