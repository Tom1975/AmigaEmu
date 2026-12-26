#pragma once
class StateArchive;
#include "Disk.h"
#include "ILogger.h"
#include "CIA8520.h"
#include "DriveSound.h"

class DiskDrive
{
public:

   DiskDrive();
   virtual ~DiskDrive();

   // Snapshot : gives every member
   void SyncState(StateArchive& archive);

   void Init(ILogger* log, CIA8520* cia);
   void Reset();
   // Noises of the mechanism (nullptr : none)
   void SetSound(DriveSound* sound) { sound_ = sound; }

   virtual void Eject();
   virtual void InsertDisk(Disk* disk);

   // The motor reaches its speed (and the drive asserts RDY) about 360 ms after it is switched on
   static const unsigned int SPIN_UP_TICKS = 11400;   // Units of Spin() : 112 CCK, 31.6 us

   void Motor(bool on) { if (!on) spin_up_ = 0; motor_ = on; if (sound_ != nullptr) sound_->SetMotor(on); }
   void Spin() { if (motor_ && spin_up_ < SPIN_UP_TICKS) spin_up_++; }
   bool IsReady() { return motor_ && spin_up_ >= SPIN_UP_TICKS; }
   // A drive plugged on the port (DF0 always)
   void Connect(bool connected) { connected_ = connected; }
   bool IsConnected() { return connected_; }
   bool IsMotorOn() {
      return motor_;
   };

   Disk* GetDisk() { return disk_inserted_; }
   bool IsDiskOn() { return disk_inserted_ != nullptr; }

   // The head can go a few cylinders after the 80 of a standard disk
   static constexpr int LAST_CYLINDER = 83;
   void Step();
   void SetDIR(bool set);
   void SetSIDE(bool set);

   bool GetCHNG() { return chng_; }
   bool GetINDEX() { return index_; }
   bool GetTRK0() { return track_ == 0; }
   bool GetWPROT() { return wprot_; }

   unsigned short ReadAndAdvance();
   // Write 16 MFM bits under the head (nothing on a protected disk), the disk turns
   void WriteAndAdvance(unsigned short data);
   unsigned char Advance();
   // The disk turns by itself while the motor is on. index_pin : the drive is selected, its index pulse reaches the CIA
   void Rotate(unsigned int bits, bool index_pin);


   unsigned char GetSide() { return side_; }
   char GetTrack() { return track_; }
   size_t GetHeadPosition() { return head_; }
private: 
   // Track under the head, nullptr if there is nothing : no disk, side or cylinder not in the image
   Track* CurrentTrack();
   // Length of a turn, also where nothing is recorded
   size_t TurnSize();
   // The disk turns by one bit
   void NextBit();

   ILogger* logger_;
   CIA8520* cia_;
   DriveSound* sound_ = nullptr;
   // Disk inserted ?
   Disk* disk_inserted_;
   
   // Side, track
   unsigned char side_;
   char track_;

   // Current data
   unsigned short data_ = 0;

   // Head position
   size_t head_;

   // Various signals
   bool motor_;
   unsigned int spin_up_;
   bool connected_;
   bool chng_;
   bool dir_;
   bool index_;
   bool wprot_;
};