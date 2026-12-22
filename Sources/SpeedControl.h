#pragma once

#include <atomic>
#include <cstdint>

// Emulation speed : 100 % is the real machine, one color clock every 1 / 3 546 895 s.
//
// No clock here : the caller gives the time and does the waiting. The time to wait is computed from the
// total number of color clocks since a reference date, so rounding or late wake-ups never add up.
class SpeedControl
{
public:
   static const int SPEED_MIN = 25;       // %
   static const int SPEED_MAX = 1000;     // %, highest limited speed
   static const int UNLIMITED = 0;        // As fast as possible

   SpeedControl();

   // 25 to 1000 %, or UNLIMITED. Other values are clamped.
   void SetSpeed(int percent);
   int GetSpeed() const { return speed_; }

   // Forget the past (start, pause, new speed) : the next call to Advance is the new reference
   void Restart() { started_ = false; }

   // cck : color clocks run since the last call. now : current time in ns (any monotonic clock).
   // Returns the time to wait in ns, 0 if there is none.
   int64_t Advance(uint64_t cck, int64_t now);

   // Real speed, in % (updated every 500 ms)
   int GetMeasuredSpeed() const { return measured_speed_; }

private:
   // Later than this, the lost time is not caught up
   static const int64_t MAX_LATE = 100000000;
   static const int64_t MEASURE_TIME = 500000000;

   std::atomic<int> speed_;
   std::atomic<int> measured_speed_;

   bool started_;
   int64_t reference_time_;
   uint64_t reference_cck_;

   int64_t measure_time_;
   uint64_t measure_cck_;
};
