#pragma once
class StateArchive;
#include "DMAControl.h"
#include "DiskController.h"
#include "SoundMixer.h"
#include "PaulaAudio.h"
class Bus;


class Paula
{
public:
   Paula(SoundMixer* sound_mixer);

   // Snapshot : gives every member
   void SyncState(StateArchive& archive);
   virtual ~Paula();

   void Tick();

   void InitLog(ILogger* log) { logger_ = log; }
//   void SetSoundMixer(SoundMixer* sound_mixer);
   void SetDiskController(DiskController* disk_controller);
   void SetDMAControl(Bus* bus, DMAControl* dma_control)
   {
      dma_control_ = dma_control;
      bus_ = bus;
   }

   // Audio
   void SetAudioChannelLocation(int channel, unsigned short address, bool low);
   void SetAudioChannelLength(int channel, unsigned short data) { audio_.SetLength(channel, data); }
   void SetAudioChannelVolume(int channel, unsigned short data) { audio_.SetVolume(channel, data); }
   void SetAudioChannelPeriod(int channel, unsigned short data) { audio_.SetPeriod(channel, data); }
   void SetAudioChannelData(int channel, unsigned short data);
   // DMA : requests are sent once per line, then each channel has its own slot
   void DmaAudioLineStart() { audio_.LatchDmaRequests(); }
   bool DmaAudioTick(unsigned int audio_channel);
   const PaulaAudio& GetAudio() const { return audio_; }

   // Disk
   bool DmaDiskTick();

   // Int
   void SetIntPin(unsigned char *interrupt_pin) { interrupt_pin_ = interrupt_pin; };
   void Reset();

   void Int(unsigned short interrupt);
   void SetDskLen(unsigned short dsklen);

   void SetIntReq(unsigned short intreq);
   void SetIntEna(unsigned short intena);
   unsigned short GetIntReqR() {
      return int_req_;
   }
   unsigned short GetIntEna();

   void SetSerPer(unsigned int serper);
   
   void SetDskSync(unsigned short data) { sync_ = data;}
   void SetDskPt(unsigned short data, bool msb);

   void SetAdkCon(unsigned short set);
   unsigned short GetAdkCon() { return adkcon_; };

   unsigned short GetDskDat() { return dsk_dat_; }
   unsigned short GetDskByte() { unsigned short tmp = dsk_byte_;  dsk_byte_ &= 0x7FFF;  return tmp; }

protected:
   // Logger
   ILogger* logger_;    // Logger

   ////////////////////////////////
   // Interruptions
   void CheckInt();

   unsigned char* interrupt_pin_;

   DMAControl* dma_control_;
   Bus* bus_;
   DiskController* disk_controller_;

   unsigned short int_req_;
   unsigned short int_ena_;

   ////////////////////////////////
   // serial port
   unsigned int serper_ = 0;
   
   ////////////////////////////////
   // Audio
   unsigned int GetAudioDma() const { return (dma_control_->dmacon_ & 0x200) ? (dma_control_->dmacon_ & 0xF) : 0; }

   PaulaAudio audio_;
   SoundMixer *sound_mixer_;

   ////////////////////////////////
   // Disk
   unsigned int dsk_counter_clock_;
   unsigned int spin_counter_clock_ = 0;

   unsigned short dsklen_ = 0;
   unsigned short adkcon_;

   unsigned short sync_ = 0;
   unsigned short dsk_dat_ = 0;
   unsigned int dsk_dat_long_;

   unsigned short dsk_dat_fetch_data_[4];
   int fetch_index_;
   int fetch_read_index_;
   unsigned short dsk_byte_;
   unsigned char disk_bit_count_ = 0;

   unsigned char shift_data_sync_;
   bool sync_ok_;
   unsigned int dsk_dma_pt_ = 0;
};
