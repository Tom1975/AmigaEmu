#include "KeyMap.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <SDL3/SDL_scancode.h>

namespace
{
   struct Entry
   {
      SDL_Scancode scancode;
      int code;
      const char* name;
   };

   // Amiga raw key codes (Hardware Reference Manual, appendix H)
   const Entry KEYS[] = {
      { SDL_SCANCODE_GRAVE, 0x00, "`" },
      { SDL_SCANCODE_1, 0x01, "1" }, { SDL_SCANCODE_2, 0x02, "2" }, { SDL_SCANCODE_3, 0x03, "3" },
      { SDL_SCANCODE_4, 0x04, "4" }, { SDL_SCANCODE_5, 0x05, "5" }, { SDL_SCANCODE_6, 0x06, "6" },
      { SDL_SCANCODE_7, 0x07, "7" }, { SDL_SCANCODE_8, 0x08, "8" }, { SDL_SCANCODE_9, 0x09, "9" },
      { SDL_SCANCODE_0, 0x0A, "0" },
      { SDL_SCANCODE_MINUS, 0x0B, "-" }, { SDL_SCANCODE_EQUALS, 0x0C, "=" }, { SDL_SCANCODE_BACKSLASH, 0x0D, "\\" },
      { SDL_SCANCODE_KP_0, 0x0F, "KP0" },
      { SDL_SCANCODE_Q, 0x10, "Q" }, { SDL_SCANCODE_W, 0x11, "W" }, { SDL_SCANCODE_E, 0x12, "E" },
      { SDL_SCANCODE_R, 0x13, "R" }, { SDL_SCANCODE_T, 0x14, "T" }, { SDL_SCANCODE_Y, 0x15, "Y" },
      { SDL_SCANCODE_U, 0x16, "U" }, { SDL_SCANCODE_I, 0x17, "I" }, { SDL_SCANCODE_O, 0x18, "O" },
      { SDL_SCANCODE_P, 0x19, "P" },
      { SDL_SCANCODE_LEFTBRACKET, 0x1A, "[" }, { SDL_SCANCODE_RIGHTBRACKET, 0x1B, "]" },
      { SDL_SCANCODE_KP_1, 0x1D, "KP1" }, { SDL_SCANCODE_KP_2, 0x1E, "KP2" }, { SDL_SCANCODE_KP_3, 0x1F, "KP3" },
      { SDL_SCANCODE_A, 0x20, "A" }, { SDL_SCANCODE_S, 0x21, "S" }, { SDL_SCANCODE_D, 0x22, "D" },
      { SDL_SCANCODE_F, 0x23, "F" }, { SDL_SCANCODE_G, 0x24, "G" }, { SDL_SCANCODE_H, 0x25, "H" },
      { SDL_SCANCODE_J, 0x26, "J" }, { SDL_SCANCODE_K, 0x27, "K" }, { SDL_SCANCODE_L, 0x28, "L" },
      { SDL_SCANCODE_SEMICOLON, 0x29, ";" }, { SDL_SCANCODE_APOSTROPHE, 0x2A, "'" },
      { SDL_SCANCODE_NONUSHASH, 0x2B, "INT1" },
      { SDL_SCANCODE_KP_4, 0x2D, "KP4" }, { SDL_SCANCODE_KP_5, 0x2E, "KP5" }, { SDL_SCANCODE_KP_6, 0x2F, "KP6" },
      { SDL_SCANCODE_NONUSBACKSLASH, 0x30, "INT2" },
      { SDL_SCANCODE_Z, 0x31, "Z" }, { SDL_SCANCODE_X, 0x32, "X" }, { SDL_SCANCODE_C, 0x33, "C" },
      { SDL_SCANCODE_V, 0x34, "V" }, { SDL_SCANCODE_B, 0x35, "B" }, { SDL_SCANCODE_N, 0x36, "N" },
      { SDL_SCANCODE_M, 0x37, "M" },
      { SDL_SCANCODE_COMMA, 0x38, "," }, { SDL_SCANCODE_PERIOD, 0x39, "." }, { SDL_SCANCODE_SLASH, 0x3A, "/" },
      { SDL_SCANCODE_KP_PERIOD, 0x3C, "KP." },
      { SDL_SCANCODE_KP_7, 0x3D, "KP7" }, { SDL_SCANCODE_KP_8, 0x3E, "KP8" }, { SDL_SCANCODE_KP_9, 0x3F, "KP9" },
      { SDL_SCANCODE_SPACE, 0x40, "SPACE" },
      { SDL_SCANCODE_BACKSPACE, 0x41, "BACKSPACE" },
      { SDL_SCANCODE_TAB, 0x42, "TAB" },
      { SDL_SCANCODE_KP_ENTER, 0x43, "ENTER" },
      { SDL_SCANCODE_RETURN, 0x44, "RETURN" },
      { SDL_SCANCODE_ESCAPE, 0x45, "ESC" },
      { SDL_SCANCODE_DELETE, 0x46, "DEL" },
      { SDL_SCANCODE_KP_MINUS, 0x4A, "KP-" },
      { SDL_SCANCODE_UP, 0x4C, "UP" }, { SDL_SCANCODE_DOWN, 0x4D, "DOWN" },
      { SDL_SCANCODE_RIGHT, 0x4E, "RIGHT" }, { SDL_SCANCODE_LEFT, 0x4F, "LEFT" },
      { SDL_SCANCODE_F1, 0x50, "F1" }, { SDL_SCANCODE_F2, 0x51, "F2" }, { SDL_SCANCODE_F3, 0x52, "F3" },
      { SDL_SCANCODE_F4, 0x53, "F4" }, { SDL_SCANCODE_F5, 0x54, "F5" }, { SDL_SCANCODE_F6, 0x55, "F6" },
      { SDL_SCANCODE_F7, 0x56, "F7" }, { SDL_SCANCODE_F8, 0x57, "F8" }, { SDL_SCANCODE_F9, 0x58, "F9" },
      { SDL_SCANCODE_F10, 0x59, "F10" },
      { SDL_SCANCODE_NUMLOCKCLEAR, 0x5A, "KP(" }, { SDL_SCANCODE_SCROLLLOCK, 0x5B, "KP)" },
      { SDL_SCANCODE_KP_DIVIDE, 0x5C, "KP/" }, { SDL_SCANCODE_KP_MULTIPLY, 0x5D, "KP*" },
      { SDL_SCANCODE_KP_PLUS, 0x5E, "KP+" },
      { SDL_SCANCODE_F11, 0x5F, "HELP" }, { SDL_SCANCODE_HOME, 0x5F, nullptr },
      { SDL_SCANCODE_LSHIFT, 0x60, "LSHIFT" }, { SDL_SCANCODE_RSHIFT, 0x61, "RSHIFT" },
      { SDL_SCANCODE_CAPSLOCK, 0x62, "CAPS" },
      { SDL_SCANCODE_LCTRL, 0x63, "CTRL" }, { SDL_SCANCODE_RCTRL, 0x63, nullptr },
      { SDL_SCANCODE_LALT, 0x64, "LALT" }, { SDL_SCANCODE_RALT, 0x65, "RALT" },
      { SDL_SCANCODE_LGUI, 0x66, "LAMIGA" }, { SDL_SCANCODE_RGUI, 0x67, "RAMIGA" },
      { SDL_SCANCODE_PAGEUP, 0x66, nullptr }, { SDL_SCANCODE_PAGEDOWN, 0x67, nullptr },
   };

   std::string Upper(std::string str)
   {
      std::transform(str.begin(), str.end(), str.begin(), [](unsigned char c) { return static_cast<char>(toupper(c)); });
      return str;
   }
}

int KeyMap::FromScancode(int scancode)
{
   for (const Entry& entry : KEYS)
   {
      if (entry.scancode == scancode)
         return entry.code;
   }
   return NONE;
}

int KeyMap::FromName(const std::string& name)
{
   const std::string upper = Upper(name);
   if (upper == "ESCAPE") return 0x45;
   if (upper == "DELETE") return 0x46;
   if (upper == "LAMIGA" || upper == "AMIGA") return 0x66;
   for (const Entry& entry : KEYS)
   {
      if (entry.name != nullptr && upper == entry.name)
         return entry.code;
   }
   // Raw code : $xx or 0xNN
   // Joystick : J<port><action>, e.g. J2LEFT, J2FIRE
   static const char* JOYSTICK_ACTIONS[] = { "UP", "DOWN", "LEFT", "RIGHT", "FIRE", "FIRE2" };
   if (upper.size() > 2 && upper[0] == 'J' && (upper[1] == '1' || upper[1] == '2'))
   {
      for (int action = 0; action < 6; action++)
         if (upper.compare(2, std::string::npos, JOYSTICK_ACTIONS[action]) == 0)
            return JOYSTICK + (upper[1] - '1') * 8 + action;
   }
   if (upper.size() > 1 && upper[0] == '$')
      return static_cast<int>(strtol(upper.c_str() + 1, nullptr, 16)) & 0x7F;
   if (upper.size() > 2 && upper[0] == '0' && upper[1] == 'X')
      return static_cast<int>(strtol(upper.c_str() + 2, nullptr, 16)) & 0x7F;
   return NONE;
}

bool KeyMap::ParseScript(const std::string& script, std::vector<ScriptedKey>& keys, std::string& error)
{
   // Frames between the press and the release of a key
   const unsigned int HOLD_FRAMES = 5;

   size_t pos = 0;
   while (pos <= script.size())
   {
      size_t end = script.find(',', pos);
      if (end == std::string::npos)
         end = script.size();
      const std::string entry = script.substr(pos, end - pos);
      pos = end + 1;
      if (entry.empty())
         continue;

      const size_t colon = entry.find(':');
      if (colon == std::string::npos || colon == 0)
      {
         error = "'" + entry + "' : expected <frame>:<key>";
         return false;
      }
      char* frame_end = nullptr;
      const unsigned long frame = strtoul(entry.c_str(), &frame_end, 10);
      if (frame_end != entry.c_str() + colon)
      {
         error = "'" + entry + "' : invalid frame";
         return false;
      }

      // Keys of this entry, pressed together
      std::vector<int> codes;
      size_t key_pos = colon + 1;
      while (key_pos <= entry.size())
      {
         size_t plus = entry.find('+', key_pos);
         // "+" alone is not a separator when it is the key itself (e.g. "KP+")
         if (plus == key_pos)
            plus = entry.find('+', key_pos + 1);
         if (plus == std::string::npos)
            plus = entry.size();
         const std::string name = entry.substr(key_pos, plus - key_pos);
         const int code = FromName(name);
         if (code == NONE)
         {
            error = "unknown key '" + name + "'";
            return false;
         }
         codes.push_back(code);
         key_pos = plus + 1;
      }
      for (int code : codes)
         keys.push_back({ static_cast<unsigned int>(frame), code, true });
      for (auto it = codes.rbegin(); it != codes.rend(); ++it)
         keys.push_back({ static_cast<unsigned int>(frame) + HOLD_FRAMES, *it, false });
   }
   std::stable_sort(keys.begin(), keys.end(), [](const ScriptedKey& a, const ScriptedKey& b) { return a.frame < b.frame; });
   return true;
}
