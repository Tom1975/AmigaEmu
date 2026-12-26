#pragma once
class StateArchive;
#include "M68k.h"
#include "Bus.h"
#include "DMAControl.h"
#include "Paula.h"
#include "Bitplanes.h"
#include "Monitor.h"
#include "Denise.h"
#include "Agnus.h"
#include "DiskController.h"
#include "Keyboard.h"
#include "ILogger.h"
#include "HardwareIO.h"
#include "ISound.h"
#include "SoundMixer.h"

class Motherboard
{
public :
   Motherboard();
   virtual ~Motherboard();

   // Snapshot : gives every member
   void SyncState(StateArchive& archive);
   // Runs until the state can be saved, in the middle of a tick. FinishTick is needed before the next Tick
   bool RunToSnapshotPoint();
   void FinishTick();

   // Init and settings
   bool Init(DisplayFrame* frame, HardwareIO* hardware, ILogger* logger, ISound* sound_player, const char* rom_path = "Kickstart 1.2.rom");

   // Access 
   M68k* GetCpu() { return &m68k_; }
   Bus* GetBus() { return &bus_; }
   Agnus* GetAgnus() { return &agnus_; }
   Denise* GetDenise() { return &denise_; }
   Paula* GetPaula() { return &paula_; }
   CIA8520* GetCiaA() { return &cia_a_; }
   CIA8520* GetCiaB() { return &cia_b_; }
   SoundMixer* GetSoundMixer() { return &sound_mixer_; }
   DiskController* GetDiskController() { return &drive_; }
   Keyboard* GetKeyboard() { return &keyboard_; }
   // Change the screen (tests)
   void SetDisplayFrame(DisplayFrame* frame) { frame_ = frame; denise_.SetDisplayFrame(frame); }
   ILogger* GetLogger() { return logger_; }
   Bitplanes * GetBitplanes() { return &bitplanes_; }
   DMAControl* GetDmaControl() { return &dma_control_; }

   unsigned char* GetRom () { return rom_; }

   // Lines implementations
   void VSync();
   void HSync();
   void ResetHCounter();

   unsigned char GetCiaPort(CIA8520* cia, bool a);
   void WriteCiaPort (CIA8520* cia, bool a, unsigned char data, unsigned char mask);

   // Bus implémentation
   unsigned int Read32(unsigned int address) { return bus_.Read32(address); };
   unsigned short Read16(unsigned int address) { return bus_.Read16(address); };
   unsigned char Read8(unsigned int address) { return bus_.Read8(address); };

   void TickDebug();
   void Tick();

   void Tick28Mhz(bool up);
   void Tick7Mhz(bool up);
   void TickCDAC(bool up);
   void TickCCK(bool up);
   void TickCCKQ(bool up);

   void Reset();
   // Power off then on : memory cleared, then reset
   void PowerOn();
   // Kickstart image (256 or 512 KB), used from the next reset
   bool LoadRom(const char* rom_path);

   // Color clocks since power on
   unsigned long long GetCckCount() const { return cck_count_; }

   // Power led : bright when CIA-A PA1 is low. The same signal switches the audio filter.
   bool GetLed() { return (cia_a_.GetPA() & 0x2) == 0; }
   bool GetDriveLed(unsigned int drive) { return drive_.IsMotorOn(drive); };

protected:

   // Memory 
   unsigned char rom_[512 * 1024];

   // Counters 
   unsigned int counters_;
   unsigned int debug_count_;
   unsigned long long cck_count_ = 0;
   // Main bus and wires
   Bus bus_;

   // Devices
   M68k m68k_;

   unsigned char count_E_;
   CIA8520 cia_a_;
   CIA8520 cia_b_;

   Keyboard keyboard_;

   DiskController drive_;

   DMAControl dma_control_;

   Agnus agnus_;           // Agnus 8371 chip
   Paula paula_;           // Paula 8364 chip
   Denise denise_;         // Denise 8362 chip
   Bitplanes bitplanes_;

   Monitor monitor_;
   HardwareIO* hardware_;

   DisplayFrame* frame_;

   ILogger* logger_;

   ISound* sound_player_;
   SoundMixer sound_mixer_;

};
