#include "KeyboardLayout.h"

#include <algorithm>
#include <cmath>

namespace
{
   struct Entry
   {
      KeyboardLayout::Key key;
      const char* name;          // nullptr : same as the label
   };

   // Raw key codes : Hardware Reference Manual, appendix H
   const Entry KEYS[] = {
      { { 0x45, "Esc", 0, 0, 1.25f, 1 }, nullptr },
      { { 0x50, "F1", 1.5f, 0, 1.25f, 1 }, nullptr }, { { 0x51, "F2", 2.75f, 0, 1.25f, 1 }, nullptr },
      { { 0x52, "F3", 4.0f, 0, 1.25f, 1 }, nullptr }, { { 0x53, "F4", 5.25f, 0, 1.25f, 1 }, nullptr },
      { { 0x54, "F5", 6.5f, 0, 1.25f, 1 }, nullptr }, { { 0x55, "F6", 8.0f, 0, 1.25f, 1 }, nullptr },
      { { 0x56, "F7", 9.25f, 0, 1.25f, 1 }, nullptr }, { { 0x57, "F8", 10.5f, 0, 1.25f, 1 }, nullptr },
      { { 0x58, "F9", 11.75f, 0, 1.25f, 1 }, nullptr }, { { 0x59, "F10", 13.0f, 0, 1.25f, 1 }, nullptr },

      { { 0x00, "`", 0, 1, 1, 1 }, nullptr },
      { { 0x01, "1", 1, 1, 1, 1 }, nullptr }, { { 0x02, "2", 2, 1, 1, 1 }, nullptr }, { { 0x03, "3", 3, 1, 1, 1 }, nullptr },
      { { 0x04, "4", 4, 1, 1, 1 }, nullptr }, { { 0x05, "5", 5, 1, 1, 1 }, nullptr }, { { 0x06, "6", 6, 1, 1, 1 }, nullptr },
      { { 0x07, "7", 7, 1, 1, 1 }, nullptr }, { { 0x08, "8", 8, 1, 1, 1 }, nullptr }, { { 0x09, "9", 9, 1, 1, 1 }, nullptr },
      { { 0x0A, "0", 10, 1, 1, 1 }, nullptr },
      { { 0x0B, "-", 11, 1, 1, 1 }, nullptr }, { { 0x0C, "=", 12, 1, 1, 1 }, nullptr }, { { 0x0D, "\\", 13, 1, 1, 1 }, nullptr },
      { { 0x41, "<-", 14, 1, 1, 1 }, "Backspace" },

      { { 0x42, "Tab", 0, 2, 1.5f, 1 }, nullptr },
      { { 0x10, "Q", 1.5f, 2, 1, 1 }, nullptr }, { { 0x11, "W", 2.5f, 2, 1, 1 }, nullptr }, { { 0x12, "E", 3.5f, 2, 1, 1 }, nullptr },
      { { 0x13, "R", 4.5f, 2, 1, 1 }, nullptr }, { { 0x14, "T", 5.5f, 2, 1, 1 }, nullptr }, { { 0x15, "Y", 6.5f, 2, 1, 1 }, nullptr },
      { { 0x16, "U", 7.5f, 2, 1, 1 }, nullptr }, { { 0x17, "I", 8.5f, 2, 1, 1 }, nullptr }, { { 0x18, "O", 9.5f, 2, 1, 1 }, nullptr },
      { { 0x19, "P", 10.5f, 2, 1, 1 }, nullptr },
      { { 0x1A, "[", 11.5f, 2, 1, 1 }, nullptr }, { { 0x1B, "]", 12.5f, 2, 1, 1 }, nullptr },
      { { 0x44, "Return", 13.5f, 2, 1.5f, 2 }, nullptr },

      { { 0x63, "Ctrl", 0, 3, 1, 1 }, nullptr }, { { 0x62, "Caps", 1, 3, 1, 1 }, "Caps Lock" },
      { { 0x20, "A", 2, 3, 1, 1 }, nullptr }, { { 0x21, "S", 3, 3, 1, 1 }, nullptr }, { { 0x22, "D", 4, 3, 1, 1 }, nullptr },
      { { 0x23, "F", 5, 3, 1, 1 }, nullptr }, { { 0x24, "G", 6, 3, 1, 1 }, nullptr }, { { 0x25, "H", 7, 3, 1, 1 }, nullptr },
      { { 0x26, "J", 8, 3, 1, 1 }, nullptr }, { { 0x27, "K", 9, 3, 1, 1 }, nullptr }, { { 0x28, "L", 10, 3, 1, 1 }, nullptr },
      { { 0x29, ";", 11, 3, 1, 1 }, nullptr }, { { 0x2A, "'", 12, 3, 1, 1 }, nullptr },

      { { 0x60, "Shift", 0, 4, 2.5f, 1 }, "Left Shift" },
      { { 0x31, "Z", 2.5f, 4, 1, 1 }, nullptr }, { { 0x32, "X", 3.5f, 4, 1, 1 }, nullptr }, { { 0x33, "C", 4.5f, 4, 1, 1 }, nullptr },
      { { 0x34, "V", 5.5f, 4, 1, 1 }, nullptr }, { { 0x35, "B", 6.5f, 4, 1, 1 }, nullptr }, { { 0x36, "N", 7.5f, 4, 1, 1 }, nullptr },
      { { 0x37, "M", 8.5f, 4, 1, 1 }, nullptr },
      { { 0x38, ",", 9.5f, 4, 1, 1 }, nullptr }, { { 0x39, ".", 10.5f, 4, 1, 1 }, nullptr }, { { 0x3A, "/", 11.5f, 4, 1, 1 }, nullptr },
      { { 0x61, "Shift", 12.5f, 4, 2.5f, 1 }, "Right Shift" },

      { { 0x64, "Alt", 1, 5, 1.25f, 1 }, "Left Alt" }, { { 0x66, "Amiga", 2.25f, 5, 1.25f, 1 }, "Left Amiga" },
      { { 0x40, "Space", 3.5f, 5, 8, 1 }, nullptr },
      { { 0x67, "Amiga", 11.5f, 5, 1.25f, 1 }, "Right Amiga" }, { { 0x65, "Alt", 12.75f, 5, 1.25f, 1 }, "Right Alt" },

      { { 0x46, "Del", 15.25f, 1, 1.5f, 1 }, nullptr }, { { 0x5F, "Help", 16.75f, 1, 1.5f, 1 }, nullptr },
      { { 0x4C, "Up", 16.25f, 4, 1, 1 }, "Cursor up" }, { { 0x4F, "Left", 15.25f, 5, 1, 1 }, "Cursor left" },
      { { 0x4D, "Down", 16.25f, 5, 1, 1 }, "Cursor down" }, { { 0x4E, "Right", 17.25f, 5, 1, 1 }, "Cursor right" },

      { { 0x5A, "(", 18.5f, 1, 1, 1 }, "Keypad (" }, { { 0x5B, ")", 19.5f, 1, 1, 1 }, "Keypad )" },
      { { 0x5C, "/", 20.5f, 1, 1, 1 }, "Keypad /" }, { { 0x5D, "*", 21.5f, 1, 1, 1 }, "Keypad *" },
      { { 0x3D, "7", 18.5f, 2, 1, 1 }, "Keypad 7" }, { { 0x3E, "8", 19.5f, 2, 1, 1 }, "Keypad 8" },
      { { 0x3F, "9", 20.5f, 2, 1, 1 }, "Keypad 9" }, { { 0x4A, "-", 21.5f, 2, 1, 1 }, "Keypad -" },
      { { 0x2D, "4", 18.5f, 3, 1, 1 }, "Keypad 4" }, { { 0x2E, "5", 19.5f, 3, 1, 1 }, "Keypad 5" },
      { { 0x2F, "6", 20.5f, 3, 1, 1 }, "Keypad 6" }, { { 0x5E, "+", 21.5f, 3, 1, 1 }, "Keypad +" },
      { { 0x1D, "1", 18.5f, 4, 1, 1 }, "Keypad 1" }, { { 0x1E, "2", 19.5f, 4, 1, 1 }, "Keypad 2" },
      { { 0x1F, "3", 20.5f, 4, 1, 1 }, "Keypad 3" }, { { 0x43, "Enter", 21.5f, 4, 1, 2 }, "Keypad Enter" },
      { { 0x0F, "0", 18.5f, 5, 2, 1 }, "Keypad 0" }, { { 0x3C, ".", 20.5f, 5, 1, 1 }, "Keypad ." },
   };
   const int KEY_COUNT = sizeof(KEYS) / sizeof(KEYS[0]);
}

int KeyboardLayout::GetKeyCount()
{
   return KEY_COUNT;
}

const KeyboardLayout::Key& KeyboardLayout::GetKey(int index)
{
   return KEYS[index].key;
}

const char* KeyboardLayout::GetName(int index)
{
   return KEYS[index].name != nullptr ? KEYS[index].name : KEYS[index].key.label;
}

int KeyboardLayout::Find(int code)
{
   for (int i = 0; i < KEY_COUNT; i++)
      if (KEYS[i].key.code == code)
         return i;
   return -1;
}

bool KeyboardLayout::IsQualifier(int code)
{
   return code >= 0x60 && code <= 0x67 && code != 0x62;
}

int KeyboardLayout::Next(int index, Direction direction, float& x)
{
   const Key& from = KEYS[index].key;
   int best = index;
   float best_score = 1e9f;
   for (int i = 0; i < KEY_COUNT; i++)
   {
      const Key& key = KEYS[i].key;
      if (i == index)
         continue;
      float score;
      if (direction == LEFT || direction == RIGHT)
      {
         // Same row (the first one, for a key two rows high)
         if (key.y > from.y || key.y + key.height <= from.y)
            continue;
         score = (direction == RIGHT) ? key.x - from.x : from.x - key.x;
         if (score < 0)
            score += 100.0f;     // Other side
      }
      else
      {
         score = (direction == DOWN) ? key.y - (from.y + from.height) : from.y - (key.y + key.height);
         if (score < 0)
            score += 10.0f;
         // Nearest row first, then nearest column
         const float side = std::max({ key.x - x, x - (key.x + key.width), 0.0f });
         score = score * 100.0f + side + std::fabs(key.x + key.width / 2 - x) * 0.01f;
      }
      if (score < best_score)
      {
         best_score = score;
         best = i;
      }
   }
   if (direction == LEFT || direction == RIGHT)
      x = KEYS[best].key.x + KEYS[best].key.width / 2;
   return best;
}
