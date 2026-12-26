#include "DiskDrive.h"
#include "StateArchive.h"

//#define LOG(x) if (logger_)logger_->Log(ILogger::SEV_DEBUG, x);
#define LOG(fmt, ...) if (logger_)logger_->Log(ILogger::Severity::SEV_DEBUG, fmt, ##__VA_ARGS__);

DiskDrive::DiskDrive() : disk_inserted_(nullptr), motor_(false), spin_up_(0), connected_(false), chng_(true), dir_(true), side_(0), track_(0), index_(false), wprot_(false), logger_(nullptr), head_(0),
cia_(nullptr)
{
}

DiskDrive::~DiskDrive()
{
   // The drive owns the inserted disk
   delete disk_inserted_;
}

void DiskDrive::Init(ILogger* log, CIA8520* cia)
{
   cia_ = cia;
   logger_ = log;
}

void DiskDrive::Reset()
{
   chng_ = true;
   Motor(false);
   side_ = 0;
   dir_ = true;
}

void DiskDrive::Eject()
{
   head_ = 0;

   // Set the CHNG as true
   chng_ = true;

   if (disk_inserted_ != nullptr && sound_ != nullptr)
      sound_->Eject();
   delete disk_inserted_;
   disk_inserted_ = nullptr;
}

void DiskDrive::InsertDisk(Disk* disk)
{
   // Eject previous disk
   Eject();

   // insert a disk.
   disk_inserted_ = disk;

   disk_inserted_->Init(logger_);
   if (sound_ != nullptr)
      sound_->Insert();
   // Disk protection
   // todo set wprot_

}

void DiskDrive::Step()
{
   if (sound_ != nullptr)
      sound_->Step();
   // The line is released by a step only if there is a disk
   if (disk_inserted_ != nullptr)
      chng_ = false;

   // Move head. The disk goes on turning : same angle on the new track
   if (dir_ && track_ < LAST_CYLINDER)
      track_++;
   else if (!dir_ && track_ > 0)
      track_--;
   head_ %= TurnSize();

   LOG("DiskDrive : STEP to %i", track_);
}

Track* DiskDrive::CurrentTrack()
{
   if (disk_inserted_ == nullptr)
      return nullptr;
   Side& side = disk_inserted_->side_[side_];
   if (track_ < 0 || static_cast<size_t>(track_) >= side.nb_tracks_ || side.track_[track_].size_ == 0)
      return nullptr;
   return &side.track_[track_];
}

size_t DiskDrive::TurnSize()
{
   const Track* track = CurrentTrack();
   return track != nullptr ? track->size_ : Track::DEFAULT_SIZE;
}

void DiskDrive::NextBit()
{
   index_ = (++head_ >= TurnSize());
   if (index_)
      head_ = 0;
   // Index : FLAG of the CIA
   if (cia_ != nullptr)
      cia_->Flag(index_);
}

void DiskDrive::SetDIR(bool set)
{
   if (dir_ != set)
   {
      dir_ = set;
      LOG("DiskDrive : DIR to %i", dir_ ? 1 : 0);
   }
}

void DiskDrive::SetSIDE(bool set)
{
   if (side_!= (set ? 1:0))
      LOG("DiskDrive : SIDE to %i", set?1:0);

   side_ = set?1:0;
   head_ %= TurnSize();
}

unsigned char DiskDrive::Advance()
{
   if (!motor_ || disk_inserted_ == nullptr) return 0;
   NextBit();
   const Track* track = CurrentTrack();
   return track != nullptr ? track->bitstream_[head_] : 0;
}

void DiskDrive::Rotate(unsigned int bits, bool index_pin)
{
   if (!motor_ || disk_inserted_ == nullptr) return;
   const size_t size = TurnSize();

   head_ += bits;
   index_ = (head_ >= size);
   if (index_) head_ %= size;
   if (index_pin && cia_ != nullptr) cia_->Flag(index_);
}

void DiskDrive::WriteAndAdvance(unsigned short data)
{
   if (disk_inserted_ == nullptr) return;
   Track* track = CurrentTrack();

   for (int i = 15; i >= 0; i--)
   {
      if (track != nullptr && !wprot_)
         track->bitstream_[head_] = (data >> i) & 1;
      NextBit();
   }
}

unsigned short DiskDrive::ReadAndAdvance()
{
   if (disk_inserted_ == nullptr) return 0;
   unsigned short data = 0;
   const Track* track = CurrentTrack();
   for (size_t i = 0; i < 16; i++)
   {
      data <<= 1;
      if (track != nullptr)
         data |= track->bitstream_[head_] & 0x1;
      NextBit();
   }
   return data;
}

/////////////////////////////////////////////////////////////////////////////
// Snapshot
void DiskDrive::SyncState(StateArchive& archive)
{
   archive.Tag(0x44525630);      // DRV0
   bool motor = motor_;
   unsigned int spin_up = spin_up_;
   archive.Sync(side_, track_, data_, head_, motor, spin_up, connected_, chng_, dir_, index_, wprot_);
   Motor(motor);                 // For the sound too
   spin_up_ = spin_up;

   // The disk itself, with what was written on it. No insertion noise
   bool disk = disk_inserted_ != nullptr;
   archive.Sync(disk);
   if (!archive.IsSaving())
   {
      delete disk_inserted_;
      disk_inserted_ = disk && archive.IsOk() ? new Disk : nullptr;
   }
   if (disk_inserted_ != nullptr)
   {
      disk_inserted_->Init(logger_);
      disk_inserted_->SyncState(archive);
   }
}
