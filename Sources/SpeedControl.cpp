#include "SpeedControl.h"
#include "AudioOutput.h"

SpeedControl::SpeedControl() : speed_(100), measured_speed_(0), started_(false),
   reference_time_(0), reference_cck_(0), measure_time_(0), measure_cck_(0)
{
}

void SpeedControl::SetSpeed(int percent)
{
   if (percent != UNLIMITED)
   {
      if (percent < SPEED_MIN) percent = SPEED_MIN;
      if (percent > SPEED_MAX) percent = SPEED_MAX;
   }
   speed_ = percent;
   Restart();
}

int64_t SpeedControl::Advance(uint64_t cck, int64_t now)
{
   if (!started_)
   {
      // These color clocks are the first ones after the reference
      started_ = true;
      reference_time_ = measure_time_ = now;
      reference_cck_ = measure_cck_ = 0;
      return 0;
   }
   reference_cck_ += cck;
   measure_cck_ += cck;

   // Measure
   if (now - measure_time_ >= MEASURE_TIME)
   {
      const double emulated = measure_cck_ / PAL_CCK_FREQUENCY;
      measured_speed_ = static_cast<int>(100.0 * emulated * 1e9 / (now - measure_time_) + 0.5);
      measure_time_ = now;
      measure_cck_ = 0;
   }

   const int speed = speed_;
   if (speed == UNLIMITED)
      return 0;

   const double due = reference_cck_ * (1e9 * 100.0 / PAL_CCK_FREQUENCY) / speed;
   const int64_t wait = reference_time_ + static_cast<int64_t>(due) - now;
   if (wait < -MAX_LATE)
   {
      // The host was too slow (or stopped) : do not run at full speed to get back
      reference_time_ = now;
      reference_cck_ = 0;
      return 0;
   }
   return wait > 0 ? wait : 0;
}
