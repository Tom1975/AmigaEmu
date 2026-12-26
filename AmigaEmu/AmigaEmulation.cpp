#include "AmigaEmulation.h"
#include "Snapshot.h"
#include <cstdarg>
#include <cstdio>

#ifdef _WIN32
#include <windows.h>
#include <timeapi.h>
#pragma comment(lib, "winmm.lib")
#endif

namespace
{
   // The default granularity of a wait is 15.6 ms on Windows : ask for 1 ms while the emulation is running
   class PreciseTimer
   {
   public:
#ifdef _WIN32
      PreciseTimer() { timeBeginPeriod(1); }
      ~PreciseTimer() { timeEndPeriod(1); }
#endif
   };
}

AmigaEmulation::AmigaEmulation(DisplayFrame* frame) : running_(false), run_(false), frame_(frame)
{
   motherboard_ = new Motherboard();
   breakpoint_handler_.Init(motherboard_);
}

AmigaEmulation::~AmigaEmulation()
{
   EndEmulation();
   delete motherboard_;
}

void AmigaEmulation::AddUpdateListener(IUpdate* listener)
{
   listeners_.push_back(listener);
}

bool AmigaEmulation::Start(const std::string& rom_path, bool start_running, bool without_rom)
{
   current_function_ = &AmigaEmulation::RunRun;

   const bool rom_ok = motherboard_->Init(frame_, &hardware_io_, this, &sound_mixer_, rom_path.c_str());
   if (!rom_ok && !without_rom)
      return false;

   if (!rom_ok)
      current_function_ = &AmigaEmulation::RunBreak;     // Nothing to run until a ROM is given (PowerOn)
   else if (start_running)
      Run();
   // Create thread with emulation handling
   emulation_thread_ = std::thread(Begin, this);
   return rom_ok;
}

void AmigaEmulation::PushAction(std::function<void()> action)
{
   std::lock_guard<std::mutex> lock(action_mutex_);
   action_list_.push_back(std::move(action));
}

void AmigaEmulation::EndEmulation()
{
   if (!emulation_thread_.joinable())
      return;
   PushAction(std::bind(&AmigaEmulation::Stop, this));

   emulation_thread_.join();
}

void AmigaEmulation::Begin(void* param)
{
   AmigaEmulation* emulator = (AmigaEmulation*)param;
   emulator->MainLoop();
}

void AmigaEmulation::Stop()
{
   run_ = false;
}
void AmigaEmulation::ActionStep()
{
   current_function_ = &AmigaEmulation::RunStep;
}

void AmigaEmulation::ActionRun()
{
   if (breakpoint_handler_.GetBreakpointNumber() > 0)
   {
      current_function_ = &AmigaEmulation::RunDebug;
   }
   else
   {
      current_function_ = &AmigaEmulation::RunRun;
   }
   
}

// Wait until the real machine would have run as many color clocks
void AmigaEmulation::Synchronize(uint64_t cck)
{
   if (cck == 0 || current_function_ == &AmigaEmulation::RunIdle)
   {
      // Stopped in the debugger : this time does not count
      running_ = false;
      speed_control_.Restart();
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
      return;
   }
   running_ = true;
   const int64_t now = std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
   const int64_t wait = speed_control_.Advance(cck, now);
   if (wait > 0)
      std::this_thread::sleep_for(std::chrono::nanoseconds(wait));
}

void AmigaEmulation::ActionBreak ()
{
   current_function_ = &AmigaEmulation::RunBreak;
}

void AmigaEmulation::ActionReset()
{
   motherboard_->Reset();
}

void AmigaEmulation::MainLoop()
{
   PreciseTimer precise_timer;
   motherboard_->Reset();
   run_ = true;
   // Main loop : Until a QUIT command is sent
   while (run_)
   {
      // Any command to run ?
      std::deque<std::function<void()>> actions;
      {
         std::lock_guard<std::mutex> lock(action_mutex_);
         actions.swap(action_list_);
      }
      for (auto& action : actions)
      {
         action();
      }

      if (paused_)
      {
         Synchronize(0);
         continue;
      }

      // 
      const uint64_t cck_before = motherboard_->GetCckCount();
      if ((this->*current_function_)() == 0)
      {
         // Set function to "idle"
         current_function_ = &AmigaEmulation::RunIdle;

         // Update
         for (auto it : listeners_)
         {
            it->Update();
         }

      }
      Synchronize(motherboard_->GetCckCount() - cck_before);
   }
}

unsigned int AmigaEmulation::RunRun()
{
   for (unsigned int i = 0; i < SLICE_CCK; i++)
      motherboard_->Tick ();

   return 1;
}

unsigned int AmigaEmulation::RunDebug()
{
   const uint64_t end = motherboard_->GetCckCount() + SLICE_CCK;
   while (motherboard_->GetCckCount() < end)
   {
      do
      {
         motherboard_->TickDebug();
      } while (motherboard_->GetCpu()->IsNewOpcode() == false);
      // End of opcode: Check breakpoints
      motherboard_->GetCpu()->NewOpcodeStopped();
      if (breakpoint_handler_.IsBreak())
      {
         return 0;
      }
   }
   return 1;
}

unsigned int AmigaEmulation::RunStep()
{
   do
   {
      motherboard_->TickDebug();
   } while (motherboard_->GetCpu()->IsNewOpcode() == false);
   motherboard_->GetCpu()->NewOpcodeStopped();
   return 0;
}

unsigned int AmigaEmulation::RunIdle()
{
   // Sleep ?
   return 1;
}

unsigned int AmigaEmulation::RunBreak()
{
   return 0;
}


void AmigaEmulation::Reset()
{
   PushAction(std::bind(&AmigaEmulation::ActionReset, this));
}

void AmigaEmulation::PowerOn(const std::string& rom_path, unsigned int slow_ram_kb, bool df1)
{
   PushAction([this, rom_path, slow_ram_kb, df1]()
   {
      if (!motherboard_->LoadRom(rom_path.c_str()))
         fprintf(stderr, "Cannot load the ROM %s\n", rom_path.c_str());
      motherboard_->GetBus()->SetSlowRamSize(slow_ram_kb * 1024);
      DiskDrive* drive = motherboard_->GetDiskController()->GetDiskDrive(1);
      drive->Connect(df1);
      if (!df1)
         drive->Eject();
      motherboard_->PowerOn();
   });
}

void AmigaEmulation::SetSpeed(int percent)
{
   PushAction([this, percent]()
   {
      speed_control_.SetSpeed(percent);
      motherboard_->GetSoundMixer()->SetSpeed(speed_control_.GetSpeed());
   });
}

void AmigaEmulation::SaveSnapshot(const std::string& path, SnapshotDone done)
{
   PushAction([this, path, done]()
   {
      std::string error;
      Snapshot::SaveFile(*motherboard_, path, error);
      motherboard_->FinishTick();
      done(error);
   });
}

void AmigaEmulation::SaveDisk(int drive, const std::string& path, SnapshotDone done)
{
   PushAction([this, drive, path, done]()
   {
      std::string error;
      Disk* disk = motherboard_->GetDiskController()->GetDiskDrive(drive)->GetDisk();
      if (disk == nullptr)
         error = "no disk in df" + std::to_string(drive);
      else
         disk->SaveFile(path, error);
      done(error);
   });
}

void AmigaEmulation::LoadSnapshot(const std::string& path, SnapshotDone done)
{
   PushAction([this, path, done]()
   {
      std::string error;
      Snapshot::LoadFile(*motherboard_, path, error);
      // Stopped in the debugger : shows the new state
      if (current_function_ == &AmigaEmulation::RunIdle)
         current_function_ = &AmigaEmulation::RunBreak;
      done(error);
   });
}

void AmigaEmulation::RecordSound(const std::string& path)
{
   PushAction([this, path]()
   {
      if (path.empty())
         motherboard_->GetSoundMixer()->StopWav();
      else if (!motherboard_->GetSoundMixer()->StartWav(path))
         fprintf(stderr, "Cannot create %s\n", path.c_str());
   });
}

void AmigaEmulation::Break()
{
   PushAction(std::bind(&AmigaEmulation::ActionBreak, this));
}

void AmigaEmulation::Step()
{
   PushAction(std::bind(&AmigaEmulation::ActionStep, this));
}

void AmigaEmulation::Run()
{
   PushAction(std::bind(&AmigaEmulation::ActionRun, this));
}

//////////////////////////////////////////////////////////////////////
// Breakpoint handling
void AmigaEmulation::AddBreakpoint(unsigned int new_bp)
{
   // check existense 
   breakpoint_handler_.AddBreakpoint(new BreakPC(motherboard_, new_bp));
}

void AmigaEmulation::RemoveBreakpoint(IBreakpointItem* bp_to_remove)
{
   breakpoint_handler_.RemoveBreakpoint(bp_to_remove);
}

void AmigaEmulation::RemoveBreakpoint(unsigned int bp_to_remove)
{
   for (int i = 0; i < breakpoint_handler_.GetBreakpointNumber(); i++)
   {
      IBreakpointItem* bp = breakpoint_handler_.GetBreakpoint(i);
      if (bp->IsThereBreakOnAdress(bp_to_remove))
      {
         breakpoint_handler_.RemoveBreakpoint(bp);
         return;
      }
   }
}
/*
template <typename T>
void func(T t)
{
   std::cout << t << std::endl;
}

template<typename T, typename... Args>
void func(T t, Args... args) // recursive variadic function
{
   std::cout << t << std::endl;

   func(args...);
}
*/
void AmigaEmulation::Log(Severity severity, const char* msg...)
{
   char buffer[1024];
   va_list args;

   va_start(args, msg);
   vsnprintf(buffer, sizeof(buffer), msg, args);

   fprintf(stderr, "%s\n", buffer);

   va_end(args);

}