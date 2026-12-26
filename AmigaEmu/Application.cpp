#include "Application.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <SDL3/SDL.h>

#include "imgui.h"
#include "imgui_internal.h"
#include "imgui_impl_sdl3.h"
#include "imgui_impl_sdlrenderer3.h"
#include "imgui_stdlib.h"
#include "ControllerPort.h"
#include "Settings.h"

namespace
{
   // Folder of the files written by the emulator : "config" in the current directory, or the folder of the user
   // when it is installed (the packages put installed.txt next to the executable, its folder is read only)
   std::string FindConfigFolder()
   {
      const char* base = SDL_GetBasePath();
      if (base != nullptr && SDL_GetPathInfo((std::string(base) + "installed.txt").c_str(), nullptr))
      {
         if (char* pref = SDL_GetPrefPath(nullptr, "AmigaEmu"))
         {
            const std::string folder = pref;
            SDL_free(pref);
            return folder;
         }
      }
      return "config/";
   }

   const char* CONFIG_FILE = "config.ini";
   const char* IMGUI_FILE = "imgui.ini";
   const char* QUICK_SNAPSHOT_FILE = "quick.uss";

   // Part of the frame buffer shown on screen. A row starts at the HSync (hpos 18) : a PAL line (227 CCK,
   // 4 columns each) ends 209 CCK later, the next columns would show the start of the next line

   const int SPEED_PRESETS[] = { 25, 50, 75, 100, 150, 200, 400, static_cast<int>(SpeedControl::UNLIMITED) };

   std::string SpeedLabel(int percent)
   {
      if (percent == SpeedControl::UNLIMITED)
         return "Maximum (no sound)";
      return std::to_string(percent) + (percent == 100 ? " % (real Amiga)" : " %");
   }
}

Application::Application() :
   quit_(false),
   speed_percent_(100),
   recording_(false),
   window_(nullptr),
   renderer_(nullptr),
   screen_texture_(nullptr),
   mouse_buttons_{ false, false, false },
   keys_down_{},
   next_scripted_key_(0),
   open_speed_popup_(false),
   custom_speed_(100),
   show_config_(false),
   rom_missing_(false),
   capture_set_(-1),
   capture_action_(-1),
   gamepad_(nullptr)
{
   emu_handler_.reset(new AmigaEmulation(&display_));
}

Application::~Application()
{
   // The emulation thread notifies the debug windows : stop it first
   emu_handler_->EndEmulation();
   CloseWindow();
}

/////////////////////////////////////////////////////////////////////////////
// Initialisation
/////////////////////////////////////////////////////////////////////////////
int Application::Run(const LaunchOptions& options)
{
   options_ = options;
   if (options_.fullscreen)
      options_.run = true;

   if (!options_.hide && !InitWindow())
      return 1;
   if (!InitEmulation())
      return 1;

   while (!quit_)
   {
      if (options_.hide)
      {
         SDL_Delay(5);
         RunPostedActions();
      }
      else
      {
         SDL_Event event;
         while (SDL_PollEvent(&event))
            ProcessEvent(event);
         RunPostedActions();
         if (!quit_)
            DrawFrame();
      }

      if (display_.IsFrameLimitReached())
      {
         // The snapshot is written by the emulation thread, then quits
         if (!options_.save_snapshot.empty())
         {
            if (!snapshot_requested_)
            {
               snapshot_requested_ = true;
               emu_handler_->SaveSnapshot(options_.save_snapshot, [this](const std::string& error)
               {
                  PostAction([this, error]()
                  {
                     if (!error.empty())
                     {
                        fprintf(stderr, "Cannot save the snapshot : %s\n", error.c_str());
                        exit_code_ = 1;
                     }
                     options_.save_snapshot.clear();
                  });
               });
            }
            continue;
         }
         // Same for the disks, one after the other
         const int drive = !options_.save_disk[0].empty() ? 0 : 1;
         if (!options_.save_disk[drive].empty())
         {
            if (!disk_requested_)
            {
               disk_requested_ = true;
               emu_handler_->SaveDisk(drive, options_.save_disk[drive], [this, drive](const std::string& error)
               {
                  PostAction([this, drive, error]()
                  {
                     if (!error.empty())
                     {
                        fprintf(stderr, "Cannot save the disk : %s\n", error.c_str());
                        exit_code_ = 1;
                     }
                     options_.save_disk[drive].clear();
                     disk_requested_ = false;
                  });
               });
            }
            continue;
         }
         if (!options_.screenshot_path.empty() && !display_.SaveLastFrame(options_.screenshot_path))
            fprintf(stderr, "Cannot save screenshot : %s (%s)\n", options_.screenshot_path.c_str(), SDL_GetError());
         printf("Frame limit reached (%u frames)\n", options_.frames);
         if (options_.dump)
            DumpState();
         return exit_code_;
      }
   }
   // Closed by the user, or an unattended run that failed
   if (exit_code_ == 0)
      SaveConfig();
   return exit_code_;
}

bool Application::InitWindow()
{
   if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD))
   {
      fprintf(stderr, "Cannot initialise SDL : %s\n", SDL_GetError());
      return false;
   }
   const float scale = SDL_GetDisplayContentScale(SDL_GetPrimaryDisplay());
   window_ = SDL_CreateWindow("AmigaEmu", static_cast<int>(960 * (scale > 0 ? scale : 1)), static_cast<int>(720 * (scale > 0 ? scale : 1)),
      SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | (options_.fullscreen ? SDL_WINDOW_FULLSCREEN : 0));
   if (window_ == nullptr)
   {
      fprintf(stderr, "Cannot create the window : %s\n", SDL_GetError());
      return false;
   }
   renderer_ = SDL_CreateRenderer(window_, nullptr);
   if (renderer_ == nullptr)
   {
      fprintf(stderr, "Cannot create the renderer : %s\n", SDL_GetError());
      return false;
   }
   SDL_SetRenderVSync(renderer_, 1);

   screen_texture_ = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STREAMING, Display::WIDTH, Display::HEIGHT);
   SDL_SetTextureScaleMode(screen_texture_, SDL_SCALEMODE_PIXELART);

   // Dear ImGui
   IMGUI_CHECKVERSION();
   ImGui::CreateContext();
   ImGuiIO& io = ImGui::GetIO();
   io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_DockingEnable;
   SDL_CreateDirectory(ConfigPath("").c_str());
   static const std::string imgui_file = ConfigPath(IMGUI_FILE);     // ImGui keeps the pointer
   io.IniFilename = imgui_file.c_str();
   ImGui::StyleColorsDark();
   ImGui::GetStyle().Colors[ImGuiCol_NavCursor] = ImVec4(1.0f, 0.55f, 0.0f, 1.0f);
   if (scale > 0)
   {
      ImGui::GetStyle().ScaleAllSizes(scale);
      ImGui::GetStyle().FontScaleDpi = scale;
   }
   ImGui_ImplSDL3_InitForSDLRenderer(window_, renderer_);
   ImGui_ImplSDLRenderer3_Init(renderer_);

   if (options_.fullscreen)
      SetFullscreen(true);

   // Debug windows : registered to the emulation before it starts
   cpu_window_.reset(new CpuWindow(emu_handler_.get()));
   memory_window_.reset(new MemoryWindow(emu_handler_.get()));
   copper_window_.reset(new CopperWindow(emu_handler_.get()));
   exec_window_.reset(new ExecWindow(emu_handler_.get()));
   exec_window_->SetDebugInterface(cpu_window_.get(), cpu_window_.get());
   bitplane_window_.reset(new BitplaneWindow(emu_handler_.get(), renderer_));
   disk_window_.reset(new DiskWindow(emu_handler_.get()));
   return true;
}

void Application::CloseWindow()
{
   if (window_ == nullptr)
      return;
   CloseGamepads();
   cpu_window_.reset();
   memory_window_.reset();
   copper_window_.reset();
   exec_window_.reset();
   bitplane_window_.reset();
   disk_window_.reset();

   if (ImGui::GetCurrentContext() != nullptr)
   {
      ImGui_ImplSDLRenderer3_Shutdown();
      ImGui_ImplSDL3_Shutdown();
      ImGui::DestroyContext();
   }
   if (screen_texture_ != nullptr)
      SDL_DestroyTexture(screen_texture_);
   if (renderer_ != nullptr)
      SDL_DestroyRenderer(renderer_);
   SDL_DestroyWindow(window_);
   window_ = nullptr;
   SDL_Quit();
}

bool Application::InitEmulation()
{
   LoadConfig();

   // Speed : command line, then last one used. An unattended run does not depend on the configuration.
   SetSpeed(options_.speed >= 0 ? options_.speed : (options_.hide ? 100 : speed_percent_));
   if (!options_.wav_path.empty())
   {
      emu_handler_->RecordSound(options_.wav_path);
      recording_ = true;
   }

   // Disks given on the command line
   if (!options_.df0_path.empty())
      InsertDisk(0, options_.df0_path);
   if (!options_.df1_path.empty())
      InsertDisk(1, options_.df1_path);

   if (options_.frames > 0)
      display_.SetFrameLimit(options_.frames);

   // Scripted keys and intermediate screenshots
   if (!options_.keys.empty())
   {
      std::string error;
      if (!KeyMap::ParseScript(options_.keys, scripted_keys_, error))
      {
         fprintf(stderr, "Invalid --keys : %s\n", error.c_str());
         return false;
      }
   }
   if (!scripted_keys_.empty() || !options_.shots.empty())
      display_.SetVSyncCallback([this](unsigned int frame) { OnVSync(frame); });

   // Machine : the configuration (the default one for an unattended run), then the command line
   running_ = options_.hide ? Configuration() : config_;
   if (!options_.rom_path.empty())
      running_.rom_path = options_.rom_path;
   if (options_.slow_ram_kb >= 0)
      running_.slow_ram_kb = static_cast<unsigned int>(options_.slow_ram_kb);
   if (!options_.df1_path.empty())
      running_.df1 = true;
   ApplyPorts();
   emu_handler_->GetMotherboard()->GetDiskController()->GetDiskDrive(1)->Connect(running_.df1);
   emu_handler_->GetMotherboard()->GetSoundMixer()->SetDriveVolume(running_.drive_volume);

   // Memory configuration : must be set before the Kickstart sizes the memory
   emu_handler_->GetMotherboard()->GetBus()->SetSlowRamSize(running_.slow_ram_kb * 1024);

   // Start the emulator thread. With a window, a missing ROM is chosen in the configuration
   const bool interactive = !options_.hide;
   if (!emu_handler_->Start(running_.rom_path, options_.run || options_.hide, interactive))
   {
      const std::string message = "Cannot load the Kickstart ROM '" + running_.rom_path + "' : " + RomInfo::FromFile(running_.rom_path).error;
      fprintf(stderr, "%s\n", message.c_str());
      if (!interactive)
         return false;
      // Not in fullscreen : it cannot be closed with a game controller. The configuration says it too
      if (!options_.fullscreen)
         SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, "AmigaEmu", (message + "\nChoose a Kickstart in the configuration.").c_str(), window_);
      rom_missing_ = true;
      config_edit_ = config_;
      show_config_ = true;
   }
   else if (!options_.load_snapshot.empty())
   {
      LoadSnapshot(options_.load_snapshot);
   }
   return true;
}

/////////////////////////////////////////////////////////////////////////////
// Configuration load / save
/////////////////////////////////////////////////////////////////////////////
std::string Application::ConfigPath(const char* file)
{
   static const std::string folder = FindConfigFolder();
   return folder + file;
}

void Application::SaveConfig()
{
   Settings settings(ConfigPath(CONFIG_FILE));
   settings.Load();

   // Breakpoints
   BreakPointHandler* bp_handler = emu_handler_->GetBreakpointHandler();
   int saved = 0;
   for (int i = 0; i < bp_handler->GetBreakpointNumber(); i++)
   {
      const char* str_def = bp_handler->GetBreakpoint(i)->GetString();
      if (str_def != nullptr)
         settings.SetString("breakpoints/" + std::to_string(saved++), str_def);
   }
   settings.SetInt("breakpoints/number", saved);

   settings.SetInt("emulation/speed", speed_percent_);
   config_.Save(settings);

   // Disks (df0, df1)
   for (int i = 0; i < 2; i++)
      if (!disk_path_[i].empty())
         settings.SetString("disk/df" + std::to_string(i) + "_path_file", disk_path_[i]);

   if (!settings.Save())
      fprintf(stderr, "Cannot save the configuration : %s\n", ConfigPath(CONFIG_FILE).c_str());
}

void Application::LoadConfig()
{
   Settings settings(ConfigPath(CONFIG_FILE));
   settings.Load();

   speed_percent_ = settings.GetInt("emulation/speed", 100);
   config_.Load(settings);

   // Breakpoints
   BreakPointHandler* bp_handler = emu_handler_->GetBreakpointHandler();
   const int nb_breakpoints = settings.GetInt("breakpoints/number", 0);
   for (int i = 0; i < nb_breakpoints; i++)
   {
      const std::string str = settings.GetString("breakpoints/" + std::to_string(i));
      if (!str.empty())
         bp_handler->CreateBreakpoint(str.c_str());
   }

   // Last disks used : proposed by the file dialog, not inserted
   for (int i = 0; i < 2; i++)
      disk_path_[i] = settings.GetString("disk/df" + std::to_string(i) + "_path_file");
}

/////////////////////////////////////////////////////////////////////////////
// Actions
/////////////////////////////////////////////////////////////////////////////
void Application::InsertDisk(int drive, const std::string& path)
{
   Disk* disk = new Disk(path, emu_handler_.get());
   if (disk->IsValid())
   {
      emu_handler_->GetMotherboard()->GetDiskController()->GetDiskDrive(drive)->InsertDisk(disk);
      // The whole path : its folder is used for the other disks
      std::error_code error;
      const std::filesystem::path absolute = std::filesystem::absolute(std::filesystem::u8path(path), error);
      disk_path_[drive] = error ? path : absolute.u8string();
   }
   else
   {
      fprintf(stderr, "Cannot load disk image : %s\n", path.c_str());
      message_ = "Cannot load the disk image " + path;
      message_end_ = SDL_GetTicks() + 10000;
      delete disk;
   }
}

void Application::EjectDisk(int drive)
{
   emu_handler_->GetMotherboard()->GetDiskController()->GetDiskDrive(drive)->Eject();
}

void Application::SaveDisk(int drive, const std::string& path)
{
   emu_handler_->SaveDisk(drive, path, [this](const std::string& error)
   {
      PostAction([this, error]()
      {
         message_ = error.empty() ? "Disk saved" : "Disk not saved : " + error;
         message_end_ = SDL_GetTicks() + (error.empty() ? 3000 : 10000);
      });
   });
}

void Application::SetSpeed(int percent)
{
   if (percent != SpeedControl::UNLIMITED)
      percent = std::clamp(percent, static_cast<int>(SpeedControl::SPEED_MIN), static_cast<int>(SpeedControl::SPEED_MAX));
   speed_percent_ = percent;
   emu_handler_->SetSpeed(percent);
}

void Application::ShowDebugger()
{
   emu_handler_->Break();
   cpu_window_->Show();
}

void Application::PostAction(std::function<void()> action)
{
   std::lock_guard<std::mutex> lock(posted_mutex_);
   posted_actions_.push_back(std::move(action));
}

void Application::RunPostedActions()
{
   std::vector<std::function<void()>> actions;
   {
      std::lock_guard<std::mutex> lock(posted_mutex_);
      actions.swap(posted_actions_);
   }
   for (auto& action : actions)
      action();
}

// Dialog of the system asked : what to do with the answer
struct Application::FileRequest
{
   Application* app;
   bool save;
   std::string title, extension, filter, start;
   std::function<void(const std::string&)> result;
   SDL_DialogFileFilter filters[2];
};

void Application::AskFile(bool save, const char* title, const char* extension, const std::string& start,
   std::function<void(const std::string&)> result)
{
   // Linux : the dialog of the system needs a portal or zenity, and may be shown nowhere without telling it.
   // Fullscreen : it cannot be used with a game controller
#ifdef SDL_PLATFORM_LINUX
   const bool browser = true;
#else
   const bool browser = fullscreen_;
#endif
   if (browser)
   {
      file_browser_.Open(title, extension, start, save, std::move(result));
      return;
   }

   FileRequest* request = new FileRequest{ this, save, title, extension, "", start, std::move(result), {} };
   char upper[8] = {};
   SDL_strlcpy(upper, extension, sizeof(upper));
   SDL_strupr(upper);
   request->filter = request->extension + ";" + upper;
   request->filters[0] = { request->title.c_str(), request->filter.c_str() };
   request->filters[1] = { "All files", "*" };
   const char* location = request->start.empty() ? nullptr : request->start.c_str();
   if (save)
      SDL_ShowSaveFileDialog(OnFile, request, window_, request->filters, 1, location);
   else
      SDL_ShowOpenFileDialog(OnFile, request, window_, request->filters, 2, location, false);
}

void Application::OnFile(void* userdata, const char* const* filelist, int)
{
   std::shared_ptr<FileRequest> request(static_cast<FileRequest*>(userdata));
   Application* app = request->app;
   if (filelist == nullptr)
   {
      // No dialog on this system
      fprintf(stderr, "File dialog : %s\n", SDL_GetError());
      app->PostAction([app, request]()
      {
         app->file_browser_.Open(request->title, request->extension, request->start, request->save, request->result);
      });
   }
   else if (filelist[0] != nullptr)
   {
      std::string path = filelist[0];
      const std::string end = "." + request->extension;
      if (request->save && (path.size() < end.size() || SDL_strcasecmp(path.c_str() + path.size() - end.size(), end.c_str()) != 0))
         path += end;
      app->PostAction([request, path]() { request->result(path); });
   }
}

void Application::AskInsertDisk(int drive)
{
   // df1 used for the first time : most often the folder of df0
   const std::string title = "Insert a disk in df" + std::to_string(drive);
   AskFile(false, title.c_str(), "adf", disk_path_[drive].empty() ? disk_path_[0] : disk_path_[drive],
      [this, drive](const std::string& path)
      {
         InsertDisk(drive, path);
         game_menu_ = false;       // Straight back to the Amiga
      });
}

void Application::AskSaveDisk(int drive)
{
   // Another file next to the one loaded : this one stays as it is, like a disk with its write protection on
   std::string start = disk_path_[drive];
   const std::string end = "-saved.adf";
   if (start.empty())
      start = "disk.adf";
   else if (start.size() < end.size() || start.compare(start.size() - end.size(), end.size(), end) != 0)
      start = std::filesystem::u8path(start).replace_extension().u8string() + end;
   const std::string title = "Save the disk of df" + std::to_string(drive);
   AskFile(true, title.c_str(), "adf", start, [this, drive](const std::string& path) { SaveDisk(drive, path); });
}

void Application::AskRom()
{
   AskFile(false, "Kickstart ROM", "rom", config_edit_.rom_path, [this](const std::string& path) { config_edit_.rom_path = path; });
}

// Snapshots
void Application::SaveSnapshot(const std::string& path)
{
   emu_handler_->SaveSnapshot(path, [this](const std::string& error)
   {
      PostAction([this, error]()
      {
         message_ = error.empty() ? "Snapshot saved" : "Snapshot not saved : " + error;
         message_end_ = SDL_GetTicks() + (error.empty() ? 3000 : 10000);
      });
   });
}

void Application::LoadSnapshot(const std::string& path)
{
   emu_handler_->LoadSnapshot(path, [this](const std::string& error)
   {
      PostAction([this, error]()
      {
         if (options_.hide)
         {
            if (!error.empty())
            {
               fprintf(stderr, "Cannot load the snapshot : %s\n", error.c_str());
               exit_code_ = 1;
               quit_ = true;
            }
            return;
         }
         message_ = error.empty() ? "Snapshot loaded" : "Snapshot not loaded : " + error;
         message_end_ = SDL_GetTicks() + (error.empty() ? 3000 : 10000);
         // The snapshot brings its slow RAM and its drives
         if (error.empty())
         {
            running_.df1 = emu_handler_->GetMotherboard()->GetDiskController()->GetDiskDrive(1)->IsConnected();
            running_.slow_ram_kb = emu_handler_->GetMotherboard()->GetBus()->GetSlowRamSize() / 1024;
         }
      });
   });
}

void Application::AskSaveSnapshot()
{
   AskFile(true, "Save a snapshot", "uss", snapshot_path_, [this](const std::string& path)
   {
      snapshot_path_ = path;
      SaveSnapshot(path);
   });
}

void Application::AskLoadSnapshot()
{
   AskFile(false, "Load a snapshot", "uss", snapshot_path_, [this](const std::string& path)
   {
      snapshot_path_ = path;
      LoadSnapshot(path);
   });
}

void Application::AskRecordSound()
{
   AskFile(true, "Record the sound", "wav", "", [this](const std::string& path)
   {
      emu_handler_->RecordSound(path);
      recording_ = true;
   });
}

/////////////////////////////////////////////////////////////////////////////
// Keyboard
/////////////////////////////////////////////////////////////////////////////
void Application::HostKey(int scancode, bool down)
{
   // A key used by an emulated joystick does not reach the Amiga keyboard
   if (down && IsJoystickKey(scancode))
      return;
   const int code = KeyMap::FromScancode(scancode);
   if (code != KeyMap::NONE)
      SetKey(code, HOST_KEYBOARD, down);
}

// The controller of the keyboard scans its matrix : it sends a code when a switch closes, another one when it opens
void Application::SetKey(int code, KeySource source, bool down)
{
   const unsigned char before = keys_down_[code];
   keys_down_[code] = static_cast<unsigned char>(down ? (before | source) : (before & ~source));
   if ((before != 0) != (keys_down_[code] != 0))
      emu_handler_->GetMotherboard()->GetKeyboard()->KeyEvent(static_cast<unsigned char>(code), down);
}

void Application::ReleaseAllKeys()
{
   for (int code = 0; code < 128; code++)
   {
      if (keys_down_[code] != 0)
      {
         keys_down_[code] = 0;
         emu_handler_->GetMotherboard()->GetKeyboard()->KeyEvent(static_cast<unsigned char>(code), false);
      }
   }
}

void Application::DumpState()
{
   // Stop the emulation first : the state does not move any more
   emu_handler_->EndEmulation();
   Motherboard* mb = emu_handler_->GetMotherboard();
   M68k* cpu = mb->GetCpu();
   printf("PC=%06X SR=%04X USP=%08X SSP=%08X\n", cpu->GetPc(), cpu->GetDataSr(), cpu->GetDataUsp(), cpu->GetDataSsp());
   for (int i = 0; i < 8; i++)
      printf("D%d=%08X%s", i, cpu->GetDataRegister(i), i == 7 ? "\n" : " ");
   for (int i = 0; i < 8; i++)
      printf("A%d=%08X%s", i, cpu->GetAddressRegister(i), i == 7 ? "\n" : " ");
   Disassembler68k disassembler;
   unsigned int address = cpu->GetPc() - 4;
   for (int i = 0; i < 8; i++)
   {
      std::string text;
      const unsigned int next = disassembler.Disassemble(mb, address, text);
      printf("  %06X: %s\n", address, text.c_str());
      address = next;
   }
}

void Application::OnVSync(unsigned int frame)
{
   Keyboard* keyboard = emu_handler_->GetMotherboard()->GetKeyboard();
   while (next_scripted_key_ < scripted_keys_.size() && scripted_keys_[next_scripted_key_].frame <= frame)
   {
      const KeyMap::ScriptedKey& key = scripted_keys_[next_scripted_key_++];
      if (key.code >= KeyMap::JOYSTICK)
      {
         // Joystick of a port : the bits of ControllerPort are in the order of the actions
         const unsigned int port = ((key.code - KeyMap::JOYSTICK) / 8) & 1;
         const unsigned char bit = static_cast<unsigned char>(1 << ((key.code - KeyMap::JOYSTICK) % 8));
         scripted_joystick_[port] = key.pressed ? (scripted_joystick_[port] | bit) : (scripted_joystick_[port] & ~bit);
         emu_handler_->GetHardwareIO()->SetJoystick(port, scripted_joystick_[port]);
         continue;
      }
      keyboard->KeyEvent(static_cast<unsigned char>(key.code), key.pressed);
   }
   if (std::find(options_.shots.begin(), options_.shots.end(), frame) != options_.shots.end())
   {
      std::string path = options_.screenshot_path;
      const size_t dot = path.rfind('.');
      const std::string suffix = "_" + std::to_string(frame);
      if (dot == std::string::npos || dot < path.find_last_of("/\\") + 1)
         path += suffix + ".png";
      else
         path.insert(dot, suffix);
      if (!display_.SaveCurrentFrame(path))
         fprintf(stderr, "Cannot save screenshot : %s\n", path.c_str());
   }
}

/////////////////////////////////////////////////////////////////////////////
// Events
/////////////////////////////////////////////////////////////////////////////
void Application::ProcessEvent(const SDL_Event& event)
{
   ImGui_ImplSDL3_ProcessEvent(&event);
   switch (event.type)
   {
   case SDL_EVENT_QUIT:
      quit_ = true;
      break;
   case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
      if (event.window.windowID == SDL_GetWindowID(window_))
         quit_ = true;
      break;
   case SDL_EVENT_DROP_FILE:
      // Dropped file : inserted in df0
      if (event.drop.data != nullptr)
         InsertDisk(0, event.drop.data);
      break;
   case SDL_EVENT_KEY_DOWN:
      // Key chosen for a joystick in the configuration (Escape : no change)
      if (capture_set_ >= 0)
      {
         if (event.key.scancode != SDL_SCANCODE_ESCAPE)
            config_edit_.keys[capture_set_].scancode[capture_action_] = event.key.scancode;
         capture_set_ = capture_action_ = -1;
         break;
      }
      if (event.key.scancode == SDL_SCANCODE_RETURN && (event.key.mod & SDL_KMOD_ALT))
      {
         if (!event.key.repeat)
            SetFullscreen(!fullscreen_);
         break;
      }
      if (event.key.scancode == SDL_SCANCODE_PAUSE && fullscreen_)
      {
         if (!event.key.repeat)
            ToggleGameMenu();
         break;
      }
      // Quick snapshot
      if (event.key.scancode == SDL_SCANCODE_F12)
      {
         if (!event.key.repeat)
         {
            if (event.key.mod & SDL_KMOD_SHIFT)
               SaveSnapshot(ConfigPath(QUICK_SNAPSHOT_FILE));
            else
               LoadSnapshot(ConfigPath(QUICK_SNAPSHOT_FILE));
         }
         break;
      }
      // The Amiga keyboard has no auto-repeat : the Amiga does it
      if (!event.key.repeat && !ImGui::GetIO().WantCaptureKeyboard)
         HostKey(event.key.scancode, true);
      break;
   case SDL_EVENT_KEY_UP:
      // Always released, even if a debug window took the focus meanwhile
      HostKey(event.key.scancode, false);
      break;
   case SDL_EVENT_WINDOW_FOCUS_LOST:
      ReleaseAllKeys();
      break;
   case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
      SelectGamepad(SDL_GetGamepadFromID(event.gbutton.which));
      break;
   case SDL_EVENT_GAMEPAD_ADDED:
      OpenGamepads();
      break;
   case SDL_EVENT_GAMEPAD_REMOVED:
      OpenGamepads();
      break;
   default:
      break;
   }
}

/////////////////////////////////////////////////////////////////////////////
// Draw
/////////////////////////////////////////////////////////////////////////////
void Application::DrawFrame()
{
   if (SDL_GetWindowFlags(window_) & SDL_WINDOW_MINIMIZED)
   {
      SDL_Delay(10);
      return;
   }

   // New frame from the emulation ?
   if (display_.GetNewFrame(frame_pixels_))
      SDL_UpdateTexture(screen_texture_, nullptr, frame_pixels_.data(), Display::WIDTH * sizeof(unsigned int));

   ImGuiIO& io = ImGui::GetIO();
   if (IsGamepadForMenu())
      io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;
   else
      io.ConfigFlags &= ~ImGuiConfigFlags_NavEnableGamepad;
   // Read from the other end of a living room
   int window_height = 0;
   SDL_GetWindowSize(window_, nullptr, &window_height);
   const float dpi = ImGui::GetStyle().FontScaleDpi;
   ImGui::GetStyle().FontScaleMain = fullscreen_ ? std::max(1.0f, window_height / (540.0f * dpi)) : 1.0f;

   ImGui_ImplSDLRenderer3_NewFrame();
   ImGui_ImplSDL3_NewFrame();
   ImGui::NewFrame();

   UpdateGamepad();
   UpdateJoysticks();
   if (fullscreen_)
   {
      DrawScreen(0);
      DrawMessage();
   }
   else
   {
      DrawMenu();
      const float status_height = ImGui::GetFrameHeight() + ImGui::GetStyle().WindowPadding.y;
      DrawScreen(status_height);
      DrawStatusBar(status_height);
   }
   DrawGameMenu();
   screen_keyboard_.Draw();
   DrawSpeedPopup();
   DrawConfigWindow();
   file_browser_.Draw();
   ui_busy_ = ImGui::IsAnyItemActive() || ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopup);
   emu_handler_->SetPaused(game_menu_ || (fullscreen_ && (show_config_ || file_browser_.IsOpen())));

   cpu_window_->Draw();
   memory_window_->Draw();
   copper_window_->Draw();
   exec_window_->Draw();
   bitplane_window_->Draw();
   disk_window_->Draw();

   ImGui::Render();
   SDL_SetRenderScale(renderer_, io.DisplayFramebufferScale.x, io.DisplayFramebufferScale.y);
   SDL_SetRenderDrawColor(renderer_, 0, 0, 0, 255);
   SDL_RenderClear(renderer_);
   ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer_);
   SDL_RenderPresent(renderer_);
}

void Application::DrawMenu()
{
   if (!ImGui::BeginMainMenuBar())
      return;

   if (ImGui::BeginMenu("General"))
   {
      if (ImGui::MenuItem("Configuration..."))
      {
         config_edit_ = config_;
         show_config_ = true;
      }
      ImGui::Separator();
      if (ImGui::MenuItem("Reset"))
         emu_handler_->Reset();
      if (ImGui::BeginMenu("Snapshot"))
      {
         if (ImGui::MenuItem("Save..."))
            AskSaveSnapshot();
         if (ImGui::MenuItem("Load..."))
            AskLoadSnapshot();
         ImGui::Separator();
         if (ImGui::MenuItem("Quick save", "Shift+F12"))
            SaveSnapshot(ConfigPath(QUICK_SNAPSHOT_FILE));
         if (ImGui::MenuItem("Quick load", "F12"))
            LoadSnapshot(ConfigPath(QUICK_SNAPSHOT_FILE));
         ImGui::EndMenu();
      }
      if (ImGui::MenuItem("Save config"))
         SaveConfig();
      if (ImGui::MenuItem("Record sound (WAV)...", nullptr, recording_))
      {
         if (recording_)
         {
            emu_handler_->RecordSound("");
            recording_ = false;
         }
         else
         {
            AskRecordSound();
         }
      }
      if (ImGui::MenuItem("Fullscreen", "Alt+Enter"))
         SetFullscreen(true);
      ImGui::Separator();
      if (ImGui::MenuItem("Quit"))
         quit_ = true;
      ImGui::EndMenu();
   }

   if (ImGui::BeginMenu("Disk drive"))
   {
      for (int drive = 0; drive < 2; drive++)
      {
         // df1 : connected in the configuration
         if (ImGui::BeginMenu(drive == 0 ? "Df0:" : "Df1:", drive == 0 || running_.df1))
         {
            if (ImGui::MenuItem("Insert disk..."))
               AskInsertDisk(drive);
            if (ImGui::MenuItem("Save disk as..."))
               AskSaveDisk(drive);
            if (ImGui::MenuItem("Eject disk"))
               EjectDisk(drive);
            ImGui::EndMenu();
         }
      }
      ImGui::EndMenu();
   }

   if (ImGui::BeginMenu("Speed"))
   {
      bool preset = false;
      for (int percent : SPEED_PRESETS)
      {
         preset |= (percent == speed_percent_);
         if (ImGui::MenuItem(SpeedLabel(percent).c_str(), nullptr, percent == speed_percent_))
            SetSpeed(percent);
      }
      if (ImGui::MenuItem("Other...", nullptr, !preset))
      {
         custom_speed_ = (speed_percent_ == SpeedControl::UNLIMITED) ? 100 : speed_percent_;
         open_speed_popup_ = true;
      }
      ImGui::EndMenu();
   }

   if (ImGui::BeginMenu("Debug"))
   {
      if (ImGui::MenuItem("CPU (break)")) ShowDebugger();
      if (ImGui::MenuItem("Memory")) memory_window_->Show();
      if (ImGui::MenuItem("Copper")) copper_window_->Show();
      if (ImGui::MenuItem("Exec")) exec_window_->Show();
      if (ImGui::MenuItem("Bitplanes")) bitplane_window_->Show();
      if (ImGui::MenuItem("Disk drives")) disk_window_->Show();
      ImGui::EndMenu();
   }

   ImGui::EndMainMenuBar();
}

void Application::SetFullscreen(bool fullscreen)
{
   fullscreen_ = fullscreen;
   game_menu_ = false;
   ReleaseAllKeys();
   SDL_SetWindowFullscreen(window_, fullscreen);
}

void Application::ToggleGameMenu()
{
   game_menu_ = !game_menu_;
   screen_keyboard_.Close();
   ReleaseAllKeys();
   if (!game_menu_)
      return;
   message_end_ = 0;

   // The other disks of a game are most often in the same folder
   menu_disks_.clear();
   std::error_code error;
   const std::filesystem::path folder = std::filesystem::u8path(disk_path_[0]).parent_path();
   for (std::filesystem::directory_iterator it(folder, error), end; !error && it != end; it.increment(error))
   {
      const std::string path = it->path().u8string();
      if (path.size() > 4 && SDL_strcasecmp(path.c_str() + path.size() - 4, ".adf") == 0)
         menu_disks_.push_back(path);
   }
   std::sort(menu_disks_.begin(), menu_disks_.end());
}

// Fullscreen has no status bar
void Application::DrawMessage()
{
   if (SDL_GetTicks() >= message_end_)
      return;
   const ImGuiViewport* viewport = ImGui::GetMainViewport();
   const float unit = ImGui::GetFontSize();
   const ImVec2 pos(viewport->Pos.x + unit, viewport->Pos.y + unit);
   const ImVec2 size = ImGui::CalcTextSize(message_.c_str());
   ImDrawList* draw = ImGui::GetForegroundDrawList();
   draw->AddRectFilled(ImVec2(pos.x - unit * 0.5f, pos.y - unit * 0.3f), ImVec2(pos.x + size.x + unit * 0.5f, pos.y + size.y + unit * 0.3f),
      IM_COL32(0, 0, 0, 180), unit * 0.3f);
   draw->AddText(pos, IM_COL32_WHITE, message_.c_str());
}

// The one that A would choose is easy to see from the other end of a room
static bool MenuButton(const char* label)
{
   const bool focused = ImGui::GetFocusID() == ImGui::GetID(label);
   if (focused)
      ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
   const bool pressed = ImGui::Button(label, ImVec2(-1, 0));
   if (focused)
      ImGui::PopStyleColor();
   return pressed;
}

// Kept open behind the configuration and the files, to come back to it with B
void Application::DrawGameMenu()
{
   if (!game_menu_ || show_config_ || file_browser_.IsOpen())
      return;

   const ImGuiViewport* viewport = ImGui::GetMainViewport();
   const float unit = ImGui::GetFontSize();
   ImGui::SetNextWindowPos(viewport->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
   ImGui::SetNextWindowSize(ImVec2(unit * 28, 0));
   bool close = !ui_busy_ && ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false);
   ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(unit * 0.5f, unit * 0.3f));
   ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(unit, unit));
   ImGui::Begin("##game_menu", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
      ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoDocking);
   if (ImGui::IsWindowAppearing())
      ImGui::SetWindowFocus();

   close |= MenuButton("Resume");
   if (ImGui::IsWindowAppearing())
      ImGui::SetItemDefaultFocus();
   if (!menu_disks_.empty())
   {
      ImGui::SeparatorText("Disk in df0");
      const float line = ImGui::GetTextLineHeightWithSpacing();
      ImGui::BeginChild("disks", ImVec2(0, line * (std::min<size_t>(menu_disks_.size(), 6) + 0.5f)), ImGuiChildFlags_NavFlattened);
      for (const std::string& path : menu_disks_)
      {
         const std::string name = path.substr(path.find_last_of("/\\") + 1);
         if (ImGui::Selectable(name.c_str(), path == disk_path_[0]))
         {
            InsertDisk(0, path);
            close = true;
         }
      }
      ImGui::EndChild();
   }
   if (MenuButton(menu_disks_.empty() ? "Insert a disk..." : "Other disk..."))
      AskInsertDisk(0);
   if (MenuButton("Save the disk..."))
      AskSaveDisk(0);
   if (MenuButton("Eject the disk"))
   {
      EjectDisk(0);
      close = true;
   }
   if (running_.df1)
   {
      ImGui::SeparatorText("Second drive");
      if (MenuButton("Disk in df1..."))
         AskInsertDisk(1);
      if (MenuButton("Save the disk of df1..."))
         AskSaveDisk(1);
      if (MenuButton("Eject the disk of df1"))
      {
         EjectDisk(1);
         close = true;
      }
   }
   ImGui::Separator();
   if (MenuButton("Amiga keyboard"))
   {
      screen_keyboard_.Open();
      close = true;
   }
   if (MenuButton("Save snapshot"))
   {
      SaveSnapshot(ConfigPath(QUICK_SNAPSHOT_FILE));
      close = true;
   }
   if (MenuButton("Load snapshot"))
   {
      LoadSnapshot(ConfigPath(QUICK_SNAPSHOT_FILE));
      close = true;
   }
   ImGui::Separator();
   ImGui::AlignTextToFramePadding();
   ImGui::TextUnformatted("Speed");
   ImGui::SameLine();
   ImGui::SetNextItemWidth(-1);
   if (ImGui::BeginCombo("##speed", SpeedLabel(speed_percent_).c_str()))
   {
      for (int percent : SPEED_PRESETS)
      {
         if (ImGui::Selectable(SpeedLabel(percent).c_str(), percent == speed_percent_))
            SetSpeed(percent);
         if (percent == speed_percent_)
            ImGui::SetItemDefaultFocus();
      }
      ImGui::EndCombo();
   }
   if (MenuButton("Configuration, buttons..."))
   {
      config_edit_ = config_;
      show_config_ = true;
   }
   if (MenuButton("Reset"))
   {
      emu_handler_->Reset();
      close = true;
   }
   if (MenuButton("Quit"))
      quit_ = true;

   if (gamepad_ != nullptr)
   {
      ImGui::Spacing();
      static const Gamepad::Hint HINTS[] = { { Gamepad::A, "Select" }, { Gamepad::B, "Back" }, { Gamepad::MENU, "Resume" } };
      Gamepad::Hints(HINTS, IM_ARRAYSIZE(HINTS));
   }
   // Up from the first line : the last one
   ImGui::NavMoveRequestTryWrapping(ImGui::GetCurrentWindow(), ImGuiNavMoveFlags_WrapY);
   ImGui::End();
   ImGui::PopStyleVar(2);
   if (close)
      game_menu_ = false;
}

void Application::DrawSpeedPopup()
{
   if (open_speed_popup_)
   {
      ImGui::OpenPopup("Speed");
      open_speed_popup_ = false;
   }
   if (ImGui::BeginPopupModal("Speed", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
   {
      ImGui::TextUnformatted("Speed, in % of a real Amiga :");
      ImGui::SetNextItemWidth(200);
      ImGui::InputInt("##speed", &custom_speed_, 5, 25);
      custom_speed_ = std::clamp(custom_speed_, static_cast<int>(SpeedControl::SPEED_MIN), static_cast<int>(SpeedControl::SPEED_MAX));
      if (ImGui::Button("OK", ImVec2(90, 0)) || ImGui::IsKeyPressed(ImGuiKey_Enter))
      {
         SetSpeed(custom_speed_);
         ImGui::CloseCurrentPopup();
      }
      ImGui::SameLine();
      if (ImGui::Button("Cancel", ImVec2(90, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape))
         ImGui::CloseCurrentPopup();
      ImGui::EndPopup();
   }
}

// The Amiga screen fills the main window, between the menu and the status bar
void Application::DrawScreen(float status_height)
{
   const ImGuiViewport* viewport = ImGui::GetMainViewport();
   ImGui::SetNextWindowPos(viewport->WorkPos);
   ImGui::SetNextWindowSize(ImVec2(viewport->WorkSize.x, viewport->WorkSize.y - status_height));
   ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
   ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0);
   ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, 1));
   const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
      ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoNav;
   ImGui::Begin("##amiga_screen", nullptr, flags);

   // The picture of a monitor : visible part of the frame only, 4:3
   const ImVec2 avail = ImGui::GetContentRegionAvail();
   const float height = std::max(8.0f, std::min(avail.x / MonitorPicture::ASPECT_RATIO, avail.y));
   const ImVec2 size(height * MonitorPicture::ASPECT_RATIO, height);
   const ImVec2 cursor = ImGui::GetCursorScreenPos();
   const ImVec2 pos(cursor.x + (avail.x - size.x) / 2, cursor.y + (avail.y - size.y) / 2);
   ImGui::SetCursorScreenPos(pos);
   ImGui::Image(ImTextureRef((ImTextureID)(intptr_t)screen_texture_), size,
      ImVec2(static_cast<float>(MonitorPicture::LEFT) / Display::WIDTH, static_cast<float>(MonitorPicture::TOP) / Display::HEIGHT),
      ImVec2(static_cast<float>(MonitorPicture::LEFT + MonitorPicture::WIDTH) / Display::WIDTH,
         static_cast<float>(MonitorPicture::TOP + MonitorPicture::HEIGHT) / Display::HEIGHT));

   // Mouse : position in Amiga pixels, buttons while over the screen (left, right, middle)
   static const ImGuiMouseButton MOUSE_BUTTONS[3] = { ImGuiMouseButton_Left, ImGuiMouseButton_Right, ImGuiMouseButton_Middle };
   HardwareInterface* hardware_io = emu_handler_->GetHardwareIO();
   const ImGuiIO& io = ImGui::GetIO();
   if (ImGui::IsItemHovered())
   {
      hardware_io->SetMouvePos(static_cast<int>((io.MousePos.x - pos.x) * MonitorPicture::WIDTH / size.x),
         static_cast<int>((io.MousePos.y - pos.y) * MonitorPicture::HEIGHT / size.y));
      for (int b = 0; b < 3; b++)
      {
         const ImGuiMouseButton button = MOUSE_BUTTONS[b];
         if (ImGui::IsMouseClicked(button) && !mouse_buttons_[b])
         {
            mouse_buttons_[b] = true;
            hardware_io->MouseClick(b, true);
         }
      }
   }
   for (int b = 0; b < 3; b++)
   {
      const ImGuiMouseButton button = MOUSE_BUTTONS[b];
      if (mouse_buttons_[b] && !ImGui::IsMouseDown(button))
      {
         mouse_buttons_[b] = false;
         hardware_io->MouseClick(b, false);
      }
   }

   ImGui::End();
   ImGui::PopStyleColor();
   ImGui::PopStyleVar(2);
}

void Application::DrawStatusBar(float status_height)
{
   const ImGuiViewport* viewport = ImGui::GetMainViewport();
   ImGui::SetNextWindowPos(ImVec2(viewport->WorkPos.x, viewport->WorkPos.y + viewport->WorkSize.y - status_height));
   ImGui::SetNextWindowSize(ImVec2(viewport->WorkSize.x, status_height));
   const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
      ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoFocusOnAppearing;
   ImGui::Begin("##status_bar", nullptr, flags);

   Motherboard* mb = emu_handler_->GetMotherboard();
   ImDrawList* draw_list = ImGui::GetWindowDrawList();
   const float h = ImGui::GetTextLineHeight();

   // Power led (CIA-A, PA1)
   ImVec2 p = ImGui::GetCursorScreenPos();
   const float led_w = h * 1.4f, led_h = h * 0.5f;
   draw_list->AddRectFilled(ImVec2(p.x, p.y + (h - led_h) / 2), ImVec2(p.x + led_w, p.y + (h + led_h) / 2),
      mb->GetLed() ? IM_COL32(255, 40, 40, 255) : IM_COL32(90, 20, 20, 255), 2.0f);
   ImGui::Dummy(ImVec2(led_w, h));
   ImGui::SameLine();
   ImGui::TextUnformatted("Power");

   // Disk drives
   for (int i = 0; i < 4; i++)
   {
      ImGui::SameLine(0, 20);
      p = ImGui::GetCursorScreenPos();
      draw_list->AddRectFilled(ImVec2(p.x, p.y + (h - led_h) / 2), ImVec2(p.x + led_w, p.y + (h + led_h) / 2),
         mb->GetDriveLed(i) ? IM_COL32(40, 255, 40, 255) : IM_COL32(20, 80, 20, 255), 2.0f);
      ImGui::Dummy(ImVec2(led_w, h));
      ImGui::SameLine();
      ImGui::Text("DF%d", i);
   }

   // Speed percentage
   ImGui::SameLine(0, 30);
   const int speed = emu_handler_->GetSpeed();
   if (speed_percent_ == SpeedControl::UNLIMITED)
      ImGui::Text("%d %% (max)", speed);
   else if (speed_percent_ != 100)
      ImGui::Text("%d %% (%d %%)", speed, speed_percent_);
   else
      ImGui::Text("%d %%", speed);

   if (recording_)
   {
      ImGui::SameLine(0, 30);
      ImGui::TextColored(ImVec4(1, 0.3f, 0.3f, 1), "REC");
   }
   if (SDL_GetTicks() < message_end_)
   {
      ImGui::SameLine(0, 30);
      ImGui::TextUnformatted(message_.c_str());
   }
   ImGui::End();
}
