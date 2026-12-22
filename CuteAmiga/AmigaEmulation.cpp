#include "AmigaEmulation.h"
#include<QDebug>

AmigaEmulation::AmigaEmulation(DisplayFrame* frame) : run_(false), frame_(frame)
{
   motherboard_ = new Motherboard();
   breakpoint_handler_.Init(motherboard_);

   time_computed_ = 0;

   time_elapsed_ = std::chrono::steady_clock::now();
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

bool AmigaEmulation::Start(const std::string& rom_path, bool start_running)
{
   current_function_ = &AmigaEmulation::RunRun;

   if (motherboard_->Init(frame_, &hardware_io_, this, &sound_mixer_, rom_path.c_str()))
   {
      if (start_running)
      {
         Run();
      }
      // Create thread with emulation handling
      emulation_thread_ = std::thread(Begin, this);
      return true;
   }
   return false;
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

void AmigaEmulation::HandleSyncro(int runtime)
{
   // rutime tick at ?? mhz => value increased in ms.
   time_computed_ += runtime / (28000/8);

   std::chrono::time_point<std::chrono::steady_clock> time_elapsed_end = std::chrono::steady_clock::now();

   std::chrono::milliseconds real_time = std::chrono::duration_cast<std::chrono::milliseconds> (time_elapsed_end - time_elapsed_);
   std::chrono::milliseconds base_realtime = real_time;

   if (std::chrono::milliseconds(time_computed_) > real_time)
   {
      std::this_thread::sleep_for(std::chrono::microseconds((std::chrono::milliseconds(time_computed_) - real_time)));
   }

   if (base_realtime.count() != 0)
   {
      speed_percent_ = (unsigned int)(time_computed_ * 100 / base_realtime.count());
   }
   else
   {
      speed_percent_ = 1000;
   }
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

      // 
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
      HandleSyncro(50000);
      //std::this_thread::sleep_for(std::chrono::microseconds(10));
   }
}

unsigned int AmigaEmulation::RunRun()
{
   for (int i = 0; i < 50000; i++)
      motherboard_->Tick ();


   return 1;
}

unsigned int AmigaEmulation::RunDebug()
{
   for (int i = 0; i < 50000 ; i++)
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
   action_list_.push_back(std::bind(&AmigaEmulation::ActionReset, this));   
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

   qDebug() << buffer;

   va_end(args);

}