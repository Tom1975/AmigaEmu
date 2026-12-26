#pragma once

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "AmigaEmulation.h"
#include "Display.h"
#include "FileBrowser.h"
#include "ToolWindows.h"
#include "KeyMap.h"
#include "Configuration.h"
#include "RomInfo.h"

struct SDL_Window;
struct SDL_Renderer;
struct SDL_Texture;
union SDL_Event;
struct SDL_Gamepad;

// Command line options
struct LaunchOptions
{
   bool hide = false;              // No window : run unattended
   bool run = false;               // Start emulation at once (forced with hide and fullscreen)
   bool fullscreen = false;        // Only the screen of the Amiga : started from Steam, a game console...
   std::string rom_path;           // Kickstart image (empty : the one of the configuration)
   std::string df0_path;           // Disk to insert in df0
   unsigned int frames = 0;        // Quit after this number of frames (0 : never)
   std::string screenshot_path;    // Save the last frame here when quitting on frame limit
   int speed = -1;                 // Speed in %, 0 : as fast as possible, -1 : last one used (100 % with hide)
   std::string load_snapshot;      // Snapshot loaded at start
   std::string save_snapshot;      // Snapshot saved when quitting on frame limit
   std::string df1_path;           // Disk to insert in df1, which is then connected
   std::string save_disk[2];       // Disks of df0 and df1 saved to these ADF when quitting on frame limit
   std::string wav_path;           // Record the sound to this file
   std::string keys;               // Scripted key presses, see KeyMap::ParseScript
   std::vector<unsigned int> shots; // Frames saved as <screenshot>_<frame>.png
   bool dump = false;              // Print the CPU state when quitting on the frame limit
   int slow_ram_kb = -1;           // Slow RAM at $C00000 in KB (-1 : the one of the configuration)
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
   // Fullscreen : menu that can be used with a game controller, instead of the menu bar
   void SetFullscreen(bool fullscreen);
   void ToggleFullscreenMenu();
   void DrawFullscreenMenu();
   // The controller drives the user interface, not the Amiga
   bool IsGamepadForMenu() const { return fullscreen_ && (fullscreen_menu_ || show_config_ || file_browser_.IsOpen()); }
   void DrawConfigWindow();
   void DrawMachineTab();
   void DrawPortsTab();
   void DrawSoundTab();

   // Keyboard
   void HostKey(int scancode, bool down);
   void ReleaseAllKeys();
   // Emulation thread, at each VSync : scripted keys and screenshots
   void OnVSync(unsigned int frame);
   void DumpState();

   // Configuration
   void SaveConfig();
   // File of the configuration folder
   static std::string ConfigPath(const char* file);
   void LoadConfig();
   // The configuration edited becomes the current one : ports at once, machine by a power cycle
   void ApplyConfig(const Configuration& config);
   void ApplyPorts();

   // Joysticks : from the keyboard (keys of the configuration) or the game controller
   void UpdateJoysticks();
   bool IsJoystickKey(int scancode) const;
   void OpenGamepad();

   // Actions
   void InsertDisk(int drive, const std::string& path);
   void EjectDisk(int drive);
   void SaveDisk(int drive, const std::string& path);
   void AskSaveDisk(int drive);
   void SetSpeed(int percent);
   void AskInsertDisk(int drive);
   void AskRecordSound();
   void AskRom();
   void SaveSnapshot(const std::string& path);
   void LoadSnapshot(const std::string& path);
   void AskSaveSnapshot();
   void AskLoadSnapshot();
   void ShowDebugger();

   // File dialog : the one of the system, or the one of the emulator
   struct FileRequest;
   void AskFile(bool save, const char* title, const char* extension, const std::string& start,
      std::function<void(const std::string&)> result);
   static void OnFile(void* userdata, const char* const* filelist, int filter);

   // File dialogs answer from any thread : the result is applied by the UI thread
   void PostAction(std::function<void()> action);
   void RunPostedActions();

   LaunchOptions options_;
   bool quit_;
   int exit_code_ = 0;
   bool snapshot_requested_ = false;   // --save-snapshot : being written
   bool disk_requested_ = false;       // --save-df0, --save-df1 : being written
   std::string message_;               // In the status bar, until message_end_ (SDL ticks)
   unsigned long long message_end_ = 0;

   // Emulation
   Display display_;
   std::unique_ptr<AmigaEmulation> emu_handler_;
   std::string disk_path_[2];          // Last disk of df0 and df1
   int speed_percent_;
   bool recording_;

   // Configuration : saved one, machine running (may come from the command line), copy being edited
   Configuration config_;
   Configuration running_;
   Configuration config_edit_;
   bool show_config_;
   bool rom_missing_;              // Started without a valid ROM : waiting for one
   std::string rom_info_path_;     // ROM described by rom_info_
   RomInfo rom_info_;
   int capture_set_;               // Key being chosen (set, action), -1 : none
   int capture_action_;
   SDL_Gamepad* gamepad_;

   // Window
   SDL_Window* window_;
   SDL_Renderer* renderer_;
   SDL_Texture* screen_texture_;
   std::vector<unsigned int> frame_pixels_;
   bool mouse_buttons_[3];
   bool keys_down_[128];          // Amiga keys pressed from the host keyboard
   std::vector<KeyMap::ScriptedKey> scripted_keys_;
   size_t next_scripted_key_;
   std::atomic<unsigned char> scripted_joystick_[2] = {};   // Joystick actions of the script
   bool fullscreen_ = false;
   bool fullscreen_menu_ = false;
   FileBrowser file_browser_;
   std::string snapshot_path_;             // Last one chosen
   std::vector<std::string> menu_disks_;   // Disk images in the folder of the current one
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
