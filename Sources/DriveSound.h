#pragma once

#include <atomic>

// Mechanical noises of a 3.5" floppy drive, from recordings of real drives (see tools/make_drive_samples.py).
//
//   - Motor : loop, whose speed and level follow the rotation
//   - Head : recorded seeks. The first step pulse starts one, it goes on while the pulses follow each other,
//     then jumps to the end of the recording, where the last step rings. One pulse alone is a click : an empty
//     drive clicks when the system looks for a disk
//   - Disk inserted, ejected
//
// Reading and writing make no noise by themselves : what is heard is the motor, and the head changing track.
//
// The drive calls the events from the emulation, the disk is inserted / ejected from the user interface.
// The sound mixer reads the result : the time is the emulated one.
class DriveSound
{
public:
   explicit DriveSound(double sample_rate);

   // Volume in %. 0 : off
   void SetVolume(int percent);
   int GetVolume() const { return volume_; }

   // Events
   void SetMotor(bool on) { motor_ = on; }
   void Step() { step_ = true; }
   void Insert() { insert_ = true; }
   void Eject() { eject_ = true; }

   // Next sample, -1.0 .. 1.0
   float Next();

private:
   // A recording being played
   struct Voice
   {
      const short* data = nullptr;     // nullptr : nothing
      int size = 0;
      double position = 0.0;           // < 0 : starts later
      double gain = 1.0;
      double fade = 0.0;               // Added to the gain for each sample, until 0.0 (stopped) or 1.0
   };

   void Play(Voice& voice, const short* data, int size, double position, bool fade_in = false);
   double Read(Voice& voice);
   void StepHead();
   double Head();

   const double ratio_;                // Samples of the recordings for one output sample
   std::atomic<int> volume_;

   std::atomic<bool> motor_;
   std::atomic<bool> insert_;
   std::atomic<bool> eject_;
   bool step_;

   // Motor
   double spin_;                       // Speed, 0.0 .. 1.0
   double spin_up_, spin_down_;
   double motor_position_;

   // Head : the recording, and the previous one fading out
   Voice head_, head_old_;
   int seek_;                          // Recording used
   double seek_left_;                  // Time before the end of the seek if there is no other step. <= 0 : ended

   Voice insert_voice_, eject_voice_;
};
