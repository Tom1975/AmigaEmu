#include "AudioOutput.h"

#include <cmath>
#include <cstring>

static const double PI = 3.14159265358979323846;

////////////////////////////////////////////////////////////
// Analog stage
AnalogStage::AnalogStage() : led_filter_(false)
{
   const double rate = GetOutputRate();

   // RC low pass
   {
      const double r = 360.0, c = 0.1e-6;
      const double k = tan(1.0 / (r * c) / (2.0 * rate));
      rc_b_ = k / (1.0 + k);
      rc_a_ = (1.0 - k) / (1.0 + k);
   }
   // LED filter
   {
      const double r1 = 10e3, r2 = 10e3, c1 = 6.8e-9, c2 = 3.9e-9;
      const double w0 = 1.0 / sqrt(r1 * r2 * c1 * c2);
      const double q = sqrt(r1 * r2 * c1 * c2) / (c2 * (r1 + r2));
      const double k = tan(w0 / (2.0 * rate));
      const double norm = 1.0 / (1.0 + k / q + k * k);
      led_b0_ = k * k * norm;
      led_b1_ = 2.0 * led_b0_;
      led_b2_ = led_b0_;
      led_a1_ = 2.0 * (k * k - 1.0) * norm;
      led_a2_ = (1.0 - k / q + k * k) * norm;
   }
   // Coupling capacitor
   {
      const double r = 1390.0, c = 22.33e-6;
      const double k = tan(1.0 / (r * c) / (2.0 * rate));
      hp_b_ = 1.0 / (1.0 + k);
      hp_a_ = (1.0 - k) / (1.0 + k);
   }
   Reset();
}

void AnalogStage::Reset()
{
   count_ = 0;
   sum_[0] = sum_[1] = 0;
   output_[0] = output_[1] = 0.0f;
   memset(side_, 0, sizeof(side_));
}

void AnalogStage::Filter()
{
   for (int i = 0; i < 2; i++)
   {
      Side& s = side_[i];

      // The tiny offset keeps the filters out of (slow) denormal numbers when there is only silence
      const double x = sum_[i] * (1.0 / (256.0 * DECIMATION)) + 1e-18;
      sum_[i] = 0;

      const double rc = rc_b_ * (x + s.rc_x) + rc_a_ * s.rc_y;
      s.rc_x = x;
      s.rc_y = rc;

      // Always computed, so there is no click when it is switched on
      const double led = led_b0_ * rc + led_b1_ * s.led_x1 + led_b2_ * s.led_x2 - led_a1_ * s.led_y1 - led_a2_ * s.led_y2;
      s.led_x2 = s.led_x1;
      s.led_x1 = rc;
      s.led_y2 = s.led_y1;
      s.led_y1 = led;

      const double in = led_filter_ ? led : rc;
      const double hp = hp_b_ * (in - s.hp_x) + hp_a_ * s.hp_y;
      s.hp_x = in;
      s.hp_y = hp;

      output_[i] = static_cast<float>(hp);
   }
   count_ = 0;
}

////////////////////////////////////////////////////////////
// Resampler
Resampler::Resampler(double input_rate, double output_rate) : input_rate_(input_rate), output_rate_(0.0),
   table_(NB_PHASES * NB_TAPS)
{
   SetOutputRate(output_rate);
   Reset();
}

void Resampler::Reset()
{
   position_ = 0.0;
   index_ = 0;
   memset(left_, 0, sizeof(left_));
   memset(right_, 0, sizeof(right_));
}

void Resampler::SetOutputRate(double output_rate)
{
   if (output_rate == output_rate_)
      return;
   output_rate_ = output_rate;
   base_step_ = step_ = input_rate_ / output_rate_;
   BuildTable();
}

static double BesselI0(double x)
{
   double sum = 1.0, term = 1.0;
   for (int k = 1; k < 40; k++)
   {
      term *= (x / (2.0 * k)) * (x / (2.0 * k));
      sum += term;
   }
   return sum;
}

void Resampler::BuildTable()
{
   // Low pass : -6 dB on 22.5 kHz for a 44.1 kHz output. More than 44.1 kHz (slow motion) : the content
   // is still in the audio range, there is no use to let the PWM carrier (55 kHz) go through.
   const double rate = output_rate_ < 48000.0 ? output_rate_ : 48000.0;
   const double cutoff = 0.51 * rate / input_rate_;
   const double beta = 6.8;            // Kaiser window, about -70 dB

   for (int phase = 0; phase < NB_PHASES; phase++)
   {
      float* taps = &table_[phase * NB_TAPS];
      const double center = (NB_TAPS - 1) / 2.0 + (phase + 0.5) / NB_PHASES - 0.5;
      double sum = 0.0;
      double values[NB_TAPS];
      for (int i = 0; i < NB_TAPS; i++)
      {
         const double t = i - center;
         const double r = t / (NB_TAPS / 2.0);
         const double window = (r > -1.0 && r < 1.0) ? BesselI0(beta * sqrt(1.0 - r * r)) : 0.0;
         const double sinc = (fabs(t) < 1e-9) ? 2.0 * cutoff : sin(2.0 * PI * cutoff * t) / (PI * t);
         values[i] = sinc * window;
         sum += values[i];
      }
      // Same gain for each phase
      for (int i = 0; i < NB_TAPS; i++)
         taps[i] = static_cast<float>(values[i] / sum);
   }
}

static short ToShort(float value)
{
   // 32000 : some room for the overshoot of the filters
   const float scaled = value * 32000.0f;
   if (scaled > 32767.0f) return 32767;
   if (scaled < -32768.0f) return -32768;
   return static_cast<short>(lrintf(scaled));
}

void Resampler::Push(float left, float right, const Output& output)
{
   left_[index_] = left_[index_ + NB_TAPS] = left;
   right_[index_] = right_[index_ + NB_TAPS] = right;
   if (++index_ == NB_TAPS)
      index_ = 0;

   while (position_ < 1.0)
   {
      const int phase = static_cast<int>(position_ * NB_PHASES);
      const float* taps = &table_[phase * NB_TAPS];
      const float* l = &left_[index_];       // Oldest one first
      const float* r = &right_[index_];

      // 8 independent sums : lets the compiler use the vector instructions
      float sum_l[8] = {};
      float sum_r[8] = {};
      for (int i = 0; i < NB_TAPS; i += 8)
      {
         for (int j = 0; j < 8; j++)
         {
            sum_l[j] += taps[i + j] * l[i + j];
            sum_r[j] += taps[i + j] * r[i + j];
         }
      }
      float out_l = 0.0f, out_r = 0.0f;
      for (int j = 0; j < 8; j++)
      {
         out_l += sum_l[j];
         out_r += sum_r[j];
      }
      output(ToShort(out_l), ToShort(out_r));
      position_ += step_;
   }
   position_ -= 1.0;
}
