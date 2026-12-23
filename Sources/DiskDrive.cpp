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
   if (disk_inserted_ != nullptr)
   {
      chng_ = false;

      // Move head
      track_ += (dir_) ? 1 : -1;
      if (track_ < 0) track_ = 0;
      if (track_ > disk_inserted_->side_[0].nb_tracks_ && disk_inserted_->side_[0].nb_tracks_ > 0) track_ = static_cast<unsigned char>(disk_inserted_->side_[0].nb_tracks_ - 1);
   }

   LOG("DiskDrive : STEP to %i", track_);

   head_ = 0;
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
}

unsigned char DiskDrive::Advance()
{
   unsigned char value = 0;
   if (motor_ && disk_inserted_ != nullptr && disk_inserted_->side_[side_].track_[track_].size_ > 0)
   {
      if (++head_ >= disk_inserted_->side_[side_].track_[track_].size_)
      {
         head_ = 0;
         index_ = true;
         // set FLAG from CIA
         if (cia_ != nullptr)
         {
            cia_->Flag(true);
         }
      }
      else
      {
         cia_->Flag(false);
         index_ = false;
      }

      value = disk_inserted_->side_[side_].track_[track_].bitstream_[head_];
   }
   return value;
}

void DiskDrive::Rotate(unsigned int bits, bool index_pin)
{
   if (!motor_ || disk_inserted_ == nullptr) return;
   const size_t size = disk_inserted_->side_[side_].track_[track_].size_;
   if (size == 0) return;

   head_ += bits;
   index_ = (head_ >= size);
   if (index_) head_ %= size;
   if (index_pin && cia_ != nullptr) cia_->Flag(index_);
}

void DiskDrive::WriteAndAdvance(unsigned short data)
{
   if (disk_inserted_ == nullptr) return;
   Track& track = disk_inserted_->side_[side_].track_[track_];
   if (track.size_ == 0) return;

   for (int i = 15; i >= 0; i--)
   {
      if (!wprot_)
         track.bitstream_[head_] = (data >> i) & 1;
      if (++head_ >= track.size_)
         head_ = 0;
      index_ = (head_ == 0);
      if (cia_ != nullptr)
         cia_->Flag(index_);
   }
}

unsigned short DiskDrive::ReadAndAdvance()
{
   unsigned short data = 0;
   if (disk_inserted_ != nullptr && disk_inserted_->side_[side_].track_[track_].size_ > 0)
   {
      for (size_t i = 0; i < 16; i++)
      {
         data <<= 1;
         data |= (disk_inserted_->side_[side_].track_[track_].bitstream_[head_++] & 0x1);

         if (head_ >= disk_inserted_->side_[side_].track_[track_].size_)
         {
            head_ = 0;
            index_ = true;
            // set FLAG from CIA
            if (cia_ != nullptr)
            {
               cia_->Flag(true);
            }
         }
         else
         {
            cia_->Flag(false);
            index_ = false;
         }
      }
   }

   //LOG("%4.4X ", data);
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
