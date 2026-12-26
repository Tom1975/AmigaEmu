#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

// Provides WinMain on Windows
#include <SDL3/SDL_main.h>

#include "Application.h"

namespace
{
   void PrintHelp(const char* program)
   {
      printf("Usage: %s [options]\n\n"
         "Options:\n"
         "  -h, --help           Display this help.\n"
         "  -v, --version        Display version information.\n"
         "  --df0 <file>         Disk image to insert in df0.\n"
         "  --df1 <file>         Same for df1, the external drive (connected for this run).\n"
         "  --rom <file>         Kickstart ROM image (default : the one of the configuration, 'Kickstart 1.2.rom').\n"
         "  --hide               Do not display any window (implies --run).\n"
         "  --run                Start emulation at once, without waiting for the debugger.\n"
         "  --fullscreen         Only the screen of the Amiga (implies --run). Menu : Pause key, or Menu on the game\n"
         "                       controller. Alt+Enter : back to the window. Default when started by Steam.\n"
         "  --window             In a window, even there.\n"
         "  --frames <n>         Quit after <n> emulated frames.\n"
         "  --screenshot <file>  Save the last frame (see --frames) to <file> (png).\n"
         "  --slow-ram <kb>      Slow RAM at $C00000 in KB : 0, 256, 512, 1024 or 1536 (default : the configuration, 512).\n"
         "                       --rom and --slow-ram are not saved. With --hide, the configuration is not used.\n"
         "  --speed <percent>    Emulation speed in %% of a real Amiga, 25 to 1000, or 'max' (no sound).\n"
         "  --wav <file>         Record the sound to <file> (WAV, 44.1 kHz, 16 bits, stereo).\n"
         "  --keys <script>      Press keys at given frames : <frame>:<key>[+<key>...],... e.g. 200:F1,400:ESC,500:LSHIFT+A.\n"
         "                       Keys : A-Z, 0-9, F1-F10, ESC, RETURN, SPACE, TAB, DEL, BACKSPACE, HELP, UP, DOWN, LEFT,\n"
         "                       RIGHT, LSHIFT, RSHIFT, CTRL, LALT, RALT, LAMIGA, RAMIGA, CAPS, KP0-KP9, or $xx (raw code).\n"
         "                       Joystick : J<port><action>, actions UP, DOWN, LEFT, RIGHT, FIRE, FIRE2 (e.g. J2LEFT+J2FIRE).\n"
         "  --dump               Print the CPU state when the frame limit is reached.\n"
         "  --snapshot <file>    Load a snapshot at start. Same Kickstart as when it was saved.\n"
         "  --save-snapshot <file>  Save a snapshot when the frame limit is reached.\n"
         "  --save-df0 <file>    Save the disk of df0, with what was written on it, when the frame limit is reached (ADF).\n"
         "  --save-df1 <file>    Same for the disk of df1.\n"
         "  --shots <n,...>      Also save frames n,... to <screenshot>_<n>.png (needs --screenshot).\n",
         program);
   }

   // Started by Steam, however it was added to its library, or in gamescope (gaming mode of SteamOS) : like a game
   // console, a window with a menu bar is of no use there
   bool IsConsole()
   {
      const char* game = getenv("SteamGameId");
      if (game != nullptr && *game != '\0' && strcmp(game, "0") != 0)
         return true;
      const char* gamepad_ui = getenv("SteamGamepadUI");
      const char* desktop = getenv("XDG_CURRENT_DESKTOP");
      return (gamepad_ui != nullptr && strcmp(gamepad_ui, "1") == 0) || (desktop != nullptr && strcmp(desktop, "gamescope") == 0);
   }

   bool ParseUnsigned(const char* text, unsigned int& value)
   {
      char* end = nullptr;
      const unsigned long result = strtoul(text, &end, 10);
      if (*text == '\0' || *text == '-' || *end != '\0')
         return false;
      value = static_cast<unsigned int>(result);
      return true;
   }
}

int main(int argc, char* argv[])
{
   LaunchOptions options;
   bool window = false;
   for (int i = 1; i < argc; i++)
   {
      // Accept -option, --option and --option=value
      std::string arg = argv[i];
      std::string value;
      bool has_value = false;
      if (arg.compare(0, 2, "--") == 0)
         arg = arg.substr(2);
      else if (arg.compare(0, 1, "-") == 0)
         arg = arg.substr(1);
      else
      {
         fprintf(stderr, "Unexpected argument '%s'\n", argv[i]);
         return 1;
      }
      const size_t equal = arg.find('=');
      if (equal != std::string::npos)
      {
         value = arg.substr(equal + 1);
         arg = arg.substr(0, equal);
         has_value = true;
      }
      auto next_value = [&](std::string& out) -> bool
      {
         if (has_value) { out = value; return true; }
         if (i + 1 >= argc) { fprintf(stderr, "Missing value for --%s\n", arg.c_str()); return false; }
         out = argv[++i];
         return true;
      };

      if (arg == "h" || arg == "help" || arg == "?")
      {
         PrintHelp(argv[0]);
         return 0;
      }
      else if (arg == "v" || arg == "version")
      {
         printf("Amiga\n");
         return 0;
      }
      else if (arg == "hide")
         options.hide = true;
      else if (arg == "fullscreen")
         options.fullscreen = true;
      else if (arg == "window")
         window = true;
      else if (arg == "run")
         options.run = true;
      else if (arg == "dump")
         options.dump = true;
      else if (arg == "df0")
      {
         if (!next_value(options.df0_path)) return 1;
      }
      else if (arg == "df1")
      {
         if (!next_value(options.df1_path)) return 1;
      }
      else if (arg == "rom")
      {
         if (!next_value(options.rom_path)) return 1;
      }
      else if (arg == "screenshot")
      {
         if (!next_value(options.screenshot_path)) return 1;
      }
      else if (arg == "wav")
      {
         if (!next_value(options.wav_path)) return 1;
      }
      else if (arg == "snapshot")
      {
         if (!next_value(options.load_snapshot)) return 1;
      }
      else if (arg == "save-snapshot")
      {
         if (!next_value(options.save_snapshot)) return 1;
      }
      else if (arg == "save-df0" || arg == "save-df1")
      {
         if (!next_value(options.save_disk[arg == "save-df1" ? 1 : 0])) return 1;
      }
      else if (arg == "keys")
      {
         if (!next_value(options.keys)) return 1;
      }
      else if (arg == "shots")
      {
         std::string text;
         if (!next_value(text)) return 1;
         size_t pos = 0;
         while (pos <= text.size())
         {
            size_t end = text.find(',', pos);
            if (end == std::string::npos)
               end = text.size();
            unsigned int frame = 0;
            if (!ParseUnsigned(text.substr(pos, end - pos).c_str(), frame))
            {
               fprintf(stderr, "Invalid --shots value\n");
               return 1;
            }
            options.shots.push_back(frame);
            pos = end + 1;
         }
      }
      else if (arg == "frames")
      {
         std::string text;
         if (!next_value(text)) return 1;
         if (!ParseUnsigned(text.c_str(), options.frames))
         {
            fprintf(stderr, "Invalid --frames value\n");
            return 1;
         }
      }
      else if (arg == "slow-ram")
      {
         std::string text;
         if (!next_value(text)) return 1;
         unsigned int kb = 0;
         if (!ParseUnsigned(text.c_str(), kb) || (kb != 0 && kb != 256 && kb != 512 && kb != 1024 && kb != 1536))
         {
            fprintf(stderr, "Invalid --slow-ram value (0, 256, 512, 1024 or 1536)\n");
            return 1;
         }
         options.slow_ram_kb = static_cast<int>(kb);
      }
      else if (arg == "speed")
      {
         std::string text;
         if (!next_value(text)) return 1;
         unsigned int percent = 0;
         if (text == "max")
            options.speed = static_cast<int>(SpeedControl::UNLIMITED);
         else if (ParseUnsigned(text.c_str(), percent) && percent >= SpeedControl::SPEED_MIN && percent <= SpeedControl::SPEED_MAX)
            options.speed = static_cast<int>(percent);
         else
         {
            fprintf(stderr, "Invalid --speed value (25 to 1000, or max)\n");
            return 1;
         }
      }
      else
      {
         fprintf(stderr, "Unknown option '%s'\n", argv[i]);
         PrintHelp(argv[0]);
         return 1;
      }
   }

   if (!options.screenshot_path.empty() && options.frames == 0 && options.shots.empty())
   {
      fprintf(stderr, "--screenshot needs --frames or --shots\n");
      return 1;
   }
   if (!options.shots.empty() && options.screenshot_path.empty())
   {
      fprintf(stderr, "--shots needs --screenshot\n");
      return 1;
   }

   if (!options.hide && !window && IsConsole())
      options.fullscreen = true;

   Application application;
   return application.Run(options);
}
