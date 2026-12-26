#pragma once

// Keyboard of the A500 shown on the screen, for a machine that has none : used with a game controller, a finger or the
// mouse. The machine goes on running, and it knows nothing of it : it only says which switches of the matrix are closed,
// their codes then go through the emulated keyboard controller and its serial line (Keyboard.h).
class ScreenKeyboard
{
public:
   static const int CODE_COUNT = 128;

   void Open();
   void Close();
   bool IsOpen() const { return open_; }

   // Game controller, every frame. pressed : buttons held, new_buttons : the ones just pressed (Gamepad::Bit).
   // now : time in ms
   void Update(unsigned int pressed, unsigned int new_buttons, unsigned long long now);
   void Draw();

   // Key held on this keyboard (Amiga raw code), also when it is closed : Caps Lock stays down
   bool IsDown(int code) const;

private:
   void Press(int code);
   void Release();

   bool open_ = false;
   bool at_top_ = false;               // Moved up, to see the bottom of the screen
   int selected_ = -1;                 // Index in KeyboardLayout
   float column_ = 0;
   int held_ = -1;                     // Code of the key held with A or a finger, -1 : none
   bool held_by_touch_ = false;
   // Qualifiers stay down until the next key, as there is only one finger to press with. Caps Lock : until pressed again,
   // as the controller of the real keyboard does
   bool latched_[CODE_COUNT] = {};
   unsigned int shortcuts_ = 0;        // Buttons held that are a key by themselves
   unsigned long long repeat_time_ = 0;
};
