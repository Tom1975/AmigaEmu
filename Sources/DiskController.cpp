#include "DiskController.h"
#include "StateArchive.h"

#define LOG(...) if (logger_)logger_->Log(ILogger::Severity::SEV_DEBUG, __VA_ARGS__);

DiskController::DiskController() : identification_(0xFFFFFFFF), identification_index_(0), chng_(true), mtr_(false), step_(false), sel_0_(false), sel_1_(false), sel_2_(false), sel_3_(false), logger_(nullptr)
, cia_(nullptr)
{
   Reset();
}

DiskController::~DiskController()
{

}

void DiskController::Init(ILogger* log, CIA8520* cia)
{
   cia_ = cia;
   logger_ = log;
   disk_drive_[0].Init(log, cia_);
   disk_drive_[1].Init(log, cia_);
   disk_drive_[2].Init(log, cia_);
   disk_drive_[3].Init(log, cia_);
   disk_drive_[0].Connect(true);
}

bool DiskController::IsMotorOn(int drive)
{
   if (drive >= 4) return false;
   return disk_drive_[drive].IsMotorOn();
}

DiskDrive* DiskController::GetDiskDrive(int drive)
{
   if (drive >= 4) return nullptr;
   return &disk_drive_[drive];
}

void DiskController::Reset()
{
   LOG("Reset");
   chng_ = true;
   for (int i = 0; i < 4; i++)
   {
      disk_drive_[i].Reset();
   }
}

void DiskController::SetCmd(unsigned char data, unsigned char mask)
{
   if (mask & 0x80)
      SetMTRON((data & 0x80) == 0x00);
   if (mask & 0x40)
      SetSEL3((data & 0x40) == 0x00);
   if (mask & 0x20)
      SetSEL2((data & 0x20) == 0x00);
   if (mask & 0x10)
      SetSEL1((data & 0x10) == 0x00);
   if (mask & 0x08)
      SetSEL0((data & 0x08) == 0x00);
   if (mask & 0x04)
      SetSIDE((data & 0x04) == 0x00);
   if (mask & 0x02)
      SetDIR((data & 0x02) == 0x00);
   if (mask & 0x01)
      SetSTEP((data & 0x01) == 0x00);
}

void DiskController::SetSEL0(bool set)
{
   if (sel_0_ != set)
   {
      if (set)
      {
         LOG(mtr_ ? "DF0: MOTOR ON" : "DF0: MOTOR OFF");
         disk_drive_[0].Motor(mtr_);
      }
      sel_0_ = set;
   }
}

void DiskController::SetSEL1(bool set)
{
   if (sel_1_ != set)
   {
      if (set)
         disk_drive_[1].Motor(mtr_);
      sel_1_ = set;
   }
}

void DiskController::SetSEL2(bool set)
{
   if (sel_2_ != set)
   {
      if (set)
         disk_drive_[2].Motor(mtr_);
      sel_2_ = set;
   }
}

void DiskController::SetSEL3(bool set)
{
   if (sel_3_ != set)
   {
      if (set)
         disk_drive_[3].Motor(mtr_);
      sel_3_ = set;
   }
}

void DiskController::SetMTRON(bool set)
{
   if (mtr_ && !set)
   {
      // reinit the shift register
      identification_index_ = 0;
   }
   mtr_ = set;
}

void DiskController::SetDIR(bool set)
{
   if (sel_0_) disk_drive_[0].SetDIR(set);
   if (sel_1_) disk_drive_[1].SetDIR(set);
   if (sel_2_) disk_drive_[2].SetDIR(set);
   if (sel_3_) disk_drive_[3].SetDIR(set);
}

void DiskController::SetSTEP(bool set)
{
   if (step_ != set)
   {
      step_ = set;
      if (step_)
      {
         LOG("DiskController : STEP");
         if (sel_0_) disk_drive_[0].Step();
         if (sel_1_) disk_drive_[1].Step();
         if (sel_2_) disk_drive_[2].Step();
         if (sel_3_) disk_drive_[3].Step();
      }
   }
}

void DiskController::SetSIDE(bool set)
{
   if (sel_0_) disk_drive_[0].SetSIDE(set);
   if (sel_1_) disk_drive_[1].SetSIDE(set);
   if (sel_2_) disk_drive_[2].SetSIDE(set);
   if (sel_3_) disk_drive_[3].SetSIDE(set);
}



// Read signals : open collector lines, asserted by any selected drive (a drive which is not connected never
// drives them : the line stays high)
bool DiskController::GetCHNG()
{
   bool chng = false;
   for (int i = 0; i < 4; i++)
      if (IsDriving(i))
         chng |= disk_drive_[i].GetCHNG();
   return chng;
}

bool DiskController::GetINDEX()
{
   bool index = false;
   for (int i = 0; i < 4; i++)
      if (IsDriving(i))
         index |= disk_drive_[i].GetINDEX();
   return index;
}

bool DiskController::GetTRK0()
{
   bool trk0 = false;
   for (int i = 0; i < 4; i++)
      if (IsDriving(i))
         trk0 |= disk_drive_[i].GetTRK0();
   return trk0;
}

bool DiskController::GetWPROT()
{
   bool prot = false;
   for (int i = 0; i < 4; i++)
      if (IsDriving(i))
         prot |= disk_drive_[i].GetWPROT();
   return prot;
}

bool DiskController::IsDriving(int drive)
{
   const bool sel[4] = { sel_0_, sel_1_, sel_2_, sel_3_ };
   return sel[drive] && disk_drive_[drive].IsConnected();
}

bool DiskController::GetDKRD()
{
   //todo
   return false;

}

void DiskController::SetWD(bool set)
{
   LOG("DF0: WD %s", set?"ON":"OFF");
}

void DiskController::SetWE(bool set)
{

}

// RDY of the selected drives : motor at speed. Motor off, the drive gives its identification bits instead.
// An absent drive leaves the line high. DF0 has no identification (line high, the system knows it is there), an
// external 3.5" double density drive answers 32 times 0
bool DiskController::GetRDY()
{
   bool ready = false;
   bool identification = false;
   for (int i = 0; i < 4; i++)
   {
      if (!IsDriving(i))
         continue;
      if (disk_drive_[i].IsMotorOn())
         ready |= disk_drive_[i].IsReady();
      else if (i > 0)
         ready = true;
      else
         identification = true;
   }
   if (identification)
   {
      ready |= ((identification_ & (1u << (31 - (identification_index_ & 31)))) == 0);
      identification_index_++;
   }
   return ready;
}

void DiskController::Spin()
{
   for (int i = 0; i < 4; i++)
      disk_drive_[i].Spin();
}

// Disk DMA : for the selected drives. The disks of the others go on turning
void DiskController::WriteNextWord(unsigned short data)
{
   for (int i = 0; i < 4; i++)
   {
      if (IsDriving(i) && disk_drive_[i].IsMotorOn())
         disk_drive_[i].WriteAndAdvance(data);
      else
         disk_drive_[i].Rotate(16, false);
   }
}

unsigned short DiskController::ReadNextWord()
{
   // Get next word on the current drive / track, and make the head advance
   unsigned short data = 0;
   for (int i = 0; i < 4; i++)
   {
      if (IsDriving(i) && disk_drive_[i].IsMotorOn())
         data |= disk_drive_[i].ReadAndAdvance();
      else
         disk_drive_[i].Rotate(16, false);
   }
   return data;
}

// Time goes by without disk DMA : every disk whose motor is on keeps turning
void DiskController::Rotate(unsigned int bits)
{
   disk_drive_[0].Rotate(bits, sel_0_);
   disk_drive_[1].Rotate(bits, sel_1_);
   disk_drive_[2].Rotate(bits, sel_2_);
   disk_drive_[3].Rotate(bits, sel_3_);
}

/////////////////////////////////////////////////////////////////////////////
// Snapshot
void DiskController::SyncState(StateArchive& archive)
{
   archive.Tag(0x44534330);      // DSC0
   archive.Sync(mtr_, sel_0_, sel_1_, sel_2_, sel_3_, step_, identification_, identification_index_, chng_);
   for (DiskDrive& drive : disk_drive_)
      drive.SyncState(archive);
}
