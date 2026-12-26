#pragma once

// Keys of an A500 keyboard, US layout : where they are, and the code sent by the keyboard controller.
//
// Each key is a switch between a row and a column of a matrix, scanned by the 6570 controller of the keyboard. The code
// is the position in this matrix, not the character printed on the key : the Amiga translates it with its key map. The
// seven qualifiers (Shift, Alt, Amiga, Ctrl) have a line of their own, to be seen along with any other key.
namespace KeyboardLayout
{
   struct Key
   {
      unsigned char code;        // Raw key code ($00 - $67)
      const char* label;
      float x, y, width, height; // In key units, from the top left corner of the keyboard
   };

   enum Direction { UP, DOWN, LEFT, RIGHT };

   const float WIDTH = 22.5f;
   const float HEIGHT = 6.0f;

   int GetKeyCount();
   const Key& GetKey(int index);
   // Index of the key with this code, -1 if there is none
   int Find(int code);
   // Name for a list : not ambiguous, unlike the label ("Keypad 1", "Left Shift"...)
   const char* GetName(int index);

   // Shift, Ctrl, Alt, Amiga : held along with another key. Not Caps Lock, that has its own latch
   bool IsQualifier(int code);

   // Key next to this one, on the other side at the end of a row or of a column.
   // x : column kept through vertical moves, as the keys are not aligned (updated by the horizontal ones)
   int Next(int index, Direction direction, float& x);
}
