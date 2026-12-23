#pragma once

#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "AmigaEmulation.h"
#include "Display.h"
#include "ToolWindows.h"
#include "KeyMap.h"

struct SDL_Window;
struct SDL_Renderer;
struct SDL_Texture;
union SDL_Event;

// Command line options
struct LaunchOptions
{
   bool hide = false;              // No window : run unattended
   bool run = false;               // Start emulation at once (forced with hide)
   std::string rom_path = "Kickstart 1.2.rom";
   std::string df0_path;           // Disk to insert in df0
   unsigned int frames = 0;        // Quit after this number of frames (0 : never)
   std::string screenshot_path;    // Save the last frame here when quitting on frame limit
   int speed = -1;                 // Speed in %, 0 : as fast as possible, -1 : last one used (100 % with hide)
   std::string wav_path;           // Record the sound to this file
   std::string keys;               // Scripted key presses, see KeyMap::ParseScript
   std::vector<unsigned int> shots; // Frames saved as <screenshot>_<frame>.png
   bool dump = false;              // Print the CPU state when quitting on the frame limit
   unsigned int slow_ram_kb = 512; // Slow RAM at $C00000 (A501 trapdoor expansion), 0 to 512 KB
};

// Main window (SDL3 + Dear ImGui) : Amiga screen, menus, status bar and debug windows
class Application
{
public:
   Application();
   ~Application();

   // Returns the process exit code
   int Run(const LaunchOptions& options);

private:
   bool InitWindow();
   void CloseWindow();
   bool InitEmulation();

   // One frame of the user interface
   void ProcessEvent(const SDL_Event& event);
   void DrawFrame();
   void DrawMenu();
   void DrawScreen(float status_height);
   void DrawStatusBar(float status_height);
   void DrawSpeedPopup();

   // Keyboard
   void HostKey(int scancode, bool down);
   void ReleaseAllKeys();
   // Emulation thread, at each VSync : scripted keys and screenshots
   void OnVSync(unsigned int frame);
   void DumpState();

   // Configuration
   void SaveConfig();
   void LoadConfig();

   // Actions
   void InsertDisk(const std::string& path);
   void EjectDisk();
   void SetSpeed(int percent);
   void AskInsertDisk();
   void AskRecordSound();
   void ShowDebugger();

   // File dialogs answer from any thread : the result is applied by the UI thread
   void PostAction(std::function<void()> action);
   void RunPostedActions();
   static void OnOpenDisk(void* userdata, const char* const* filelist, int filter);
   static void OnSaveWav(void* userdata, const char* const* filelist, int filter);

   LaunchOptions options_;
   bool quit_;

   // Emulation
   Display display_;
   std::unique_ptr<AmigaEmulation> emu_handler_;
   std::string df0_path_;
   int speed_percent_;
   bool recording_;

   // Window
   SDL_Window* window_;
   SDL_Renderer* renderer_;
   SDL_Texture* screen_texture_;
   std::vector<unsigned int> frame_pixels_;
   bool mouse_buttons_[3];
   bool keys_down_[128];          // Amiga keys pressed from the host keyboard
   std::vector<KeyMap::ScriptedKey> scripted_keys_;
   size_t next_scripted_key_;
   bool open_speed_popup_;
   int custom_speed_;

   // Debug windows
   std::unique_ptr<CpuWindow> cpu_window_;
   std::unique_ptr<MemoryWindow> memory_window_;
   std::unique_ptr<CopperWindow> copper_window_;
   std::unique_ptr<ExecWindow> exec_window_;
   std::unique_ptr<BitplaneWindow> bitplane_window_;
   std::unique_ptr<DiskWindow> disk_window_;

   std::mutex posted_mutex_;
   std::vector<std::function<void()>> posted_actions_;
};
