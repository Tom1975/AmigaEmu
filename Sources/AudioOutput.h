#pragma once

#include <functional>
#include <vector>

// PAL color clock : 28.37516 MHz / 8
static const double PAL_CCK_FREQUENCY = 3546895.0;

// Audio stage of the A500 motherboard, between the Paula output pins and the RCA jacks.
//
//   Paula ---[ RC low pass ]---[ "LED" low pass ]---[ coupling capacitor ]--- RCA
//
//   - RC low pass, always there : 360 ohm, 0.1 uF         => 1st order, 4421 Hz
//   - LED filter, Sallen-Key around an op-amp : 2 x 10 kohm, 6.8 nF, 3.9 nF
//                                                         => 2nd order, 3091 Hz, Q = 0.66
//     On when the power led is bright (CIA-A PA1 = 0), otherwise bypassed.
//   - Coupling : 22.33 uF into 1390 ohm                   => 1st order high pass, 5.1 Hz
//
// The input is the exact sum of the DACs at each color clock (with the volume PWM). It is averaged on
// 8 color clocks : exact integration, whose zeros are on the multiples of 443 kHz that would fold back.
// The filters then run at this 443 kHz rate, where their digital version is the analog one in the
// audio range.
class AnalogStage
{
public:
   static const int DECIMATION = 8;
   static double GetOutputRate() { return PAL_CCK_FREQUENCY / DECIMATION; }

   AnalogStage();
   void Reset();
   void SetLedFilter(bool on) { led_filter_ = on; }
   bool GetLedFilter() const { return led_filter_; }

   // One color clock. Returns true when a filtered value is ready (once every DECIMATION calls).
   bool Push(int left, int right)
   {
      sum_[0] += left;
      sum_[1] += right;
      if (++count_ < DECIMATION)
         return false;
      Filter();
      return true;
   }
   // -1.0 .. 1.0 (two channels at full volume)
   float GetLeft() const { return output_[0]; }
   float GetRight() const { return output_[1]; }

private:
   void Filter();

   bool led_filter_;
   int count_;
   int sum_[2];
   float output_[2];

   // Coefficients
   double rc_b_, rc_a_;
   double led_b0_, led_b1_, led_b2_, led_a1_, led_a2_;
   double hp_b_, hp_a_;

   // State, for each side
   struct Side
   {
      double rc_x, rc_y;
      double led_x1, led_x2, led_y1, led_y2;
      double hp_x, hp_y;
   } side_[2];
};

// Band-limited sample rate conversion (windowed sinc, polyphase) of a stereo stream.
class Resampler
{
public:
   typedef std::function<void(short left, short right)> Output;

   Resampler(double input_rate, double output_rate);
   void Reset();

   // Output rate as seen from the emulated time : playing at half the speed needs twice more samples
   // for each emulated second. The low pass filter follows it.
   void SetOutputRate(double output_rate);
   // Small correction of the rate (around 1.0), to follow the clock of the sound card
   void SetAdjust(double adjust) { step_ = base_step_ / adjust; }

   void Push(float left, float right, const Output& output);

private:
   static const int NB_TAPS = 320;
   static const int NB_PHASES = 256;

   void BuildTable();

   double input_rate_;
   double output_rate_;
   double base_step_;
   double step_;                 // Input samples for one output sample
   double position_;             // Time of the next output sample, from the last input one
   int index_;
   std::vector<float> table_;
   // History, written twice to be always contiguous
   float left_[NB_TAPS * 2];
   float right_[NB_TAPS * 2];
};
