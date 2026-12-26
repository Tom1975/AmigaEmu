#include <ios>
#include <sstream>
#include <iostream>
#include <iomanip>
#include <cstring>

#include "Paula.h"
#include "StateArchive.h"
#include "Bus.h"

#define LOG(...) if (logger_)logger_->Log(ILogger::Severity::SEV_DEBUG, __VA_ARGS__);


// Interrupt bits definition
#define SETCLR 0x8000
#define INTEN  0x4000
#define EXTER  0x2000
#define DSKSYN 0x1000
#define RBF    0x0800
#define AUD3   0x0400
#define AUD2   0x0200
#define AUD1   0x0100
#define AUD0   0x0080
#define BLIT   0x0040
#define VERTB  0x0020
#define COPER  0x0010
#define PORTS  0x0008
#define SOFT   0x0004
#define DSKBLK 0x0002
#define TBE    0x0001

Paula::Paula(SoundMixer* sound_mixer) : adkcon_(0), interrupt_pin_(nullptr), dsk_byte_(0), dsk_dat_long_(0),
shift_data_sync_(0), sync_ok_(false), sound_mixer_(sound_mixer), dsk_counter_clock_(0), fetch_index_(0), fetch_read_index_(0), logger_(nullptr)
{
   memset(dsk_dat_fetch_data_, 0, sizeof(dsk_dat_fetch_data_));
   Reset();
}

Paula::~Paula()
{

}

void Paula::Reset()
{
   int_ena_ = 0;
   int_req_ = 0;
   audio_.Reset();
   shift_data_sync_ = 0;
   sync_ok_ = false;
   adkcon_ = 0;
   dsk_counter_clock_ = 0;
   disk_bit_count_ = 16;
}


void Paula::SetDiskController(DiskController* disk_controller)
{
   disk_controller_ = disk_controller;
}

////////////////////////////////
// CCK Tick
void Paula::Tick()
{

   if (++spin_counter_clock_ >= 112)
   {
      spin_counter_clock_ = 0;
      disk_controller_->Spin();
   }

   // The disk turns even without DMA : a bit lasts 2 us (7 CCK), a word 112 CCK. During DMA, the head moves with the reads.
   if (dsk_byte_ & 0x4000)
   {
      dsk_counter_clock_ = 0;
   }
   else if (++dsk_counter_clock_ >= 112)
   {
      dsk_counter_clock_ = 0;
      disk_controller_->Rotate(16);
   }

   // Audio channels, then their analog output
   const unsigned short interrupt = audio_.Tick(GetAudioDma(), int_req_);
   if (interrupt != 0)
      Int(interrupt);
   sound_mixer_->Tick(audio_.GetLeft(), audio_.GetRight());
}

////////////////////////////////
// Audio
void Paula::SetAudioChannelLocation(int channel, unsigned short address, bool low)
{
   if (low)
      audio_.SetLocationLow(channel, address);
   else
      audio_.SetLocationHigh(channel, address);
}

void Paula::SetAudioChannelData(int channel, unsigned short data)
{
   const unsigned short interrupt = audio_.WriteData(channel, data, GetAudioDma(), int_req_);
   if (interrupt != 0)
      Int(interrupt);
}

// DMA slot of an audio channel. Returns true if the bus cycle is used.
bool Paula::DmaAudioTick(unsigned int audio_channel)
{
   unsigned int address;
   if ((GetAudioDma() & (1 << audio_channel)) == 0 || !audio_.DmaSlot(audio_channel, address))
      return false;
   SetAudioChannelData(audio_channel, bus_->Read16(address));
   return true;
}

////////////////////////////////
// DMA Disk
bool Paula::DmaDiskTick()
{
   // During DMA, if (adkcon_ & 0x400) => DMA transfert begin with sync.
   // If dma, do it
   // Write : the words are read from memory and written on the disk from the current position of the head
   if ((dsk_byte_ & 0x6000) == 0x6000)
   {
      unsigned short length = dsklen_ & 0x3FFF;
      disk_controller_->WriteNextWord(bus_->Read16(dsk_dma_pt_));
      dsk_dma_pt_ += 2;
      length -= 1;
      dsklen_ = (dsklen_ & 0xC000) | length;
      if (length == 0)
      {
         dsk_byte_ &= ~0x6000;
         Int(0x2);
      }
      return true;
   }

   if (dsk_byte_ & 0x4000)
   {
      // Read next word to data
      unsigned short length = dsklen_ & 0x3FFF;

      // Read from disk
      dsk_dat_ = disk_controller_->ReadNextWord();
      dsk_dat_long_ <<= 16;
      dsk_dat_long_ |= dsk_dat_;
      bool bsync_now = true;
      if (adkcon_ & 0x400) // Test WORDSYNC bit ?
      {
         dsk_byte_ &= ~0x1000;
         for (int i = 15; i >= 0; i--)
         {
            if (((dsk_dat_long_ >> i) & 0xFFFF)== sync_)
            {
               // set dskbytr, launch int if necessary
               dsk_byte_ |= 0x1000;
               Int(0x1000);
               // Set index to shift when reading data
               if (adkcon_ & 0x400)
               {
                  if (!sync_ok_) bsync_now = false;
                  sync_ok_ = true;
                  shift_data_sync_ = i;
               }
               break;
            }
         }
      }
      
      // Write to memory
      //bus_->Write16(dsk_dma_pt_, dsk_dat_);
      // Only if sync is done
      if (sync_ok_ && bsync_now)
      {
         static std::stringstream str_log;
         static int count = 0;
         count++;
         unsigned short wd = (dsk_dat_long_ >> shift_data_sync_);

         /*str_log << std::hex << std::uppercase << std::setfill('0') << std::setw(2) << ((unsigned int)(wd >> 8)) << " " << ((unsigned int)(wd & 0xFF)) << " ";
         if (count == 16)
         {
            LOG(str_log.str().c_str());
            str_log.str(std::string());;
            count = 0;
         }*/
         bus_->Write16(dsk_dma_pt_, wd);

         
         length -= 1;

         dsklen_ &= 0xC000;
         dsklen_ |= length;

         dsk_dma_pt_ += 2;
         if (length == 0)
         {
            // End of DMA : 
            dsk_byte_ &= ~0x4000;

            // int;
            Int(0x2);

            // set various data

         }
      }
      
      

      return true;
   }

   return false;
}

////////////////////////////////
// Disk
void Paula::SetDskPt(unsigned short data, bool msb)
{
   if (msb)
   {
      dsk_dma_pt_ &= 0xFFFF;
      dsk_dma_pt_ |= (data<<16);
   }
   else
   {
      dsk_dma_pt_ &= 0xFFFF0000;
      dsk_dma_pt_ |= data ;
   }
}

void Paula::SetDskLen(unsigned short dsklen)
{
   // Check for DMA start
   if (dsklen_&dsklen & 0x8000)
   {
      // Double length setting : DMA can start
      if ((dma_control_->dmacon_ & 0x210) == 0x210 && (dsklen & 0x3FFF) != 0)
      {
         // Start DMA ! DSKBYTR : DMAON, DISKWRITE
         sync_ok_ = ((adkcon_ & 0x400) == 0);
         dsk_byte_ = (dsk_byte_ & ~0x2000) | 0x4000 | (dsklen & 0x4000 ? 0x2000 : 0);
      }
   }
   else if ((dsklen & 0x8000) == 0)
   {
      // DMA off
      dsk_byte_ &= ~0x6000;
   }
   dsklen_ = dsklen;
}

void Paula::SetAdkCon(unsigned short set)
{
   if (set & 0x8000)
      adkcon_ |= (set & 0x7FFF);
   else
      adkcon_ &= ((~set) & 0x7FFF);
   audio_.SetAdkCon(adkcon_);
}

////////////////////////////////
// Interruptions
void Paula::SetIntReq(unsigned short intreq)
{
   //
   // Bits 0-13 are requests (bit 13 = EXTER, CIA-B). Bit 14 (INTEN) has no meaning here.
   if (intreq & 0x8000)
      int_req_ |= (intreq & 0x3FFF);
   else
      int_req_ &= ~(intreq & 0x3FFF);
   CheckInt();
}

void Paula::SetIntEna(unsigned short intena)
{
   //
   if (intena & 0x8000)
      int_ena_ |= (intena & 0x7FFF);
   else
      int_ena_ &= ((~intena) & 0x7FFF);

   CheckInt();
}

unsigned short Paula::GetIntEna()
{
   //
   return int_ena_ ;
}

void Paula::SetSerPer(unsigned int serper)
{
   serper_ = serper;
}

void Paula::Int(unsigned short interrupt)
{
   int_req_ |= interrupt;
   CheckInt();
}

void Paula::CheckInt()
{
   if (interrupt_pin_ == nullptr)
      return;

   // IPL level = highest enabled pending request (0 if none or INTEN cleared)
   unsigned char level = 0;
   if (int_ena_ & INTEN)
   {
      const unsigned short pending = int_ena_ & int_req_ & 0x3FFF;
      if (pending & EXTER) level = 6;
      else if (pending & (DSKSYN | RBF)) level = 5;
      else if (pending & (AUD3 | AUD2 | AUD1 | AUD0)) level = 4;
      else if (pending & (BLIT | VERTB | COPER)) level = 3;
      else if (pending & PORTS) level = 2;
      else if (pending & (SOFT | DSKBLK | TBE)) level = 1;
   }
   *interrupt_pin_ = level;
}

/////////////////////////////////////////////////////////////////////////////
// Snapshot
void Paula::SyncState(StateArchive& archive)
{
   archive.Tag(0x50415530);      // PAU0
   archive.Sync(int_req_, int_ena_, serper_, dsk_counter_clock_, spin_counter_clock_, dsklen_, adkcon_, sync_, dsk_dat_, dsk_dat_long_,
      dsk_dat_fetch_data_, fetch_index_, fetch_read_index_, dsk_byte_, disk_bit_count_, shift_data_sync_, sync_ok_, dsk_dma_pt_);
   audio_.SyncState(archive);
}
