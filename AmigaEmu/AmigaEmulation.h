#pragma once

#include <atomic>
#include <chrono>
#include <thread>
#include <queue>
#include <functional>
#include <mutex>
#include <string>

#include "ALSoundMixer.h"
#include "Motherboard.h"
#include "Breakpoint.h"
#include "HardwareInterface.h"
#include "SpeedControl.h"

class IUpdate
{
public:
   virtual void Update() = 0;
};

class AmigaEmulation : public ILogger
{
public:
   AmigaEmulation(DisplayFrame* frame);
   virtual ~AmigaEmulation();

   // Initialisation
   void AddUpdateListener(IUpdate*);

   // Start / Stop / Steps
   // rom_path : Kickstart image. start_running : run at once instead of waiting for the debugger.
   // Returns false if the ROM cannot be loaded : the emulation is then started (stopped) only with without_rom
   bool Start(const std::string& rom_path = "Kickstart 1.2.rom", bool start_running = false, bool without_rom = false);
   void EndEmulation();

   // Access
   Motherboard* GetMotherboard() { return motherboard_; }
   M68k* GetCpu() {return motherboard_->GetCpu(); }
   Copper* GetCopper() { return motherboard_->GetAgnus()->GetCopper(); }
   HardwareInterface * GetHardwareIO() {
      return &hardware_io_;
   }
   // Main functions
   void Reset();
   // Power off, new machine (Kickstart, slow RAM), power on. The ROM must be valid (see RomInfo)
   void PowerOn(const std::string& rom_path, unsigned int slow_ram_kb, bool df1);
   void Break();
   void Step();
   void Run();
   // Holds the 28 MHz crystal that every clock of the machine comes from : all the chips stop on the same cycle, then go
   // on as if nothing happened. The time spent does not exist for the Amiga. Unlike Break, the debugger is not involved
   void SetPaused(bool paused) { paused_ = paused; }

   // Breakpoint handler access
   BreakPointHandler* GetBreakpointHandler() {
      return &breakpoint_handler_;   
   }
   void AddBreakpoint(unsigned int new_bp);
   void RemoveBreakpoint(IBreakpointItem*  bp_to_remove);
   void RemoveBreakpoint(unsigned int bp_to_remove);

   // Logger
   virtual void Log(Severity severity, const char* msg...);

   // static function
   static void Begin(void* param);

   // Speed in % of the real machine : 25 to 1000, or SpeedControl::UNLIMITED
   void SetSpeed(int percent);
   // Speed really reached, 0 when the emulation is stopped
   int GetSpeed() { return running_ ? speed_control_.GetMeasuredSpeed() : 0; }

   // Snapshot of the machine (see Snapshot.h). done : called by the emulation thread, with an empty error if it worked
   typedef std::function<void(const std::string& error)> SnapshotDone;
   void SaveSnapshot(const std::string& path, SnapshotDone done);
   void LoadSnapshot(const std::string& path, SnapshotDone done);

   // Write the disk of a drive, with what the Amiga wrote on it, to an ADF file. done : as for the snapshots
   void SaveDisk(int drive, const std::string& path, SnapshotDone done);

   // Record the sound to a WAV file. An empty path stops the record
   void RecordSound(const std::string& path);
protected:

   void MainLoop();
   void Synchronize(uint64_t cck);

   // Color clocks run between two synchronisations (5 ms)
   static const unsigned int SLICE_CCK = 17734;
   SpeedControl speed_control_;
   std::atomic<bool> running_;
   std::atomic<bool> paused_{ false };

   typedef unsigned int (AmigaEmulation::*RunFunc)();
   RunFunc current_function_;

   // Run specific function pointers
   unsigned int RunRun();
   unsigned int RunDebug();
   unsigned int RunStep();
   unsigned int RunIdle();
   unsigned int RunBreak();

   // Listener list
   std::vector< IUpdate*> listeners_;

   // Thread state
   std::thread emulation_thread_;
   bool run_;

   // Action queue (filled by the GUI thread, consumed by the emulation thread)
   void PushAction(std::function<void()> action);
   std::mutex action_mutex_;
   std::deque<std::function<void()>> action_list_;

   // Action functions
   void Stop();
   void ActionStep();
   void ActionRun();
   void ActionBreak();
   void ActionReset();

   // Breakpoints handler
   BreakPointHandler breakpoint_handler_;

   // Inner attributes
   Motherboard  * motherboard_;
   DisplayFrame* frame_;
   HardwareInterface hardware_io_;

   ALSoundMixer sound_mixer_;
};
