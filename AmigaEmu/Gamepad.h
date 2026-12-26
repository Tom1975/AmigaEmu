#pragma once

#include <string>

struct SDL_Gamepad;

// Game controller with the buttons of an Xbox one : names, what each button does on the Amiga, icons
namespace Gamepad
{
   enum Button
   {
      A, B, X, Y, LB, RB, LT, RT, LS, RS,          // Can be given to something of the Amiga
      BIND_COUNT,
      MENU = BIND_COUNT, VIEW, DPAD_UP, DPAD_DOWN, DPAD_LEFT, DPAD_RIGHT,
      BUTTON_COUNT,
      DPAD = BUTTON_COUNT, RIGHT_STICK,            // Only for the icons
   };
   inline unsigned int Bit(Button button) { return 1u << button; }

   // What a button does : an Amiga key ($00 - $67), or one of these
   enum Action
   {
      NOTHING = -1,
      JOYSTICK = 0x100,      // + number of the bit of ControllerPort : up, down, left, right, fire, fire 2
      MOUSE = 0x200,         // + button : left, right, middle
   };
   const int JOYSTICK_ACTIONS = 6;
   const int MOUSE_ACTIONS = 3;

   const char* ButtonName(int button);
   const char* ButtonId(int button);               // In the configuration file
   int DefaultAction(int button);
   const char* ActionName(int action);
   // In the configuration file. ActionFromId : false if unknown
   std::string ActionId(int action);
   bool ActionFromId(const std::string& id, int& action);

   // Buttons pressed (Bit), the triggers are buttons too, the left stick is the d-pad
   unsigned int ReadButtons(SDL_Gamepad* gamepad);

   // Line of icons, each one with its text : what the buttons do in a window
   struct Hint
   {
      int button;
      const char* text;
   };
   void Icon(int button);
   void Hints(const Hint* hints, int count);
}
