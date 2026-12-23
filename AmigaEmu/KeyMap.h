#pragma once

#include <string>
#include <vector>

// Host keys -> Amiga raw key codes (A500, US layout positions)
namespace KeyMap
{
   const int NONE = -1;
   // Joystick actions in a script : JOYSTICK + port * 8 + bit of ControllerPort (J1UP... J2FIRE2)
   const int JOYSTICK = 0x100;

   // SDL scancode -> Amiga raw code, NONE if not mapped
   int FromScancode(int scancode);

   // Name used on the command line ("F1", "ESC", "RETURN", "A", "LSHIFT"...) -> Amiga raw code, NONE if unknown
   int FromName(const std::string& name);

   // Scripted key presses : "<frame>:<key>[+<key>...][,<frame>:<key>...]", e.g. "200:F1,400:ESC,500:LSHIFT+A".
   // The keys of one entry are pressed in order at this frame and released (reverse order) a few frames later.
   struct ScriptedKey
   {
      unsigned int frame;
      int code;
      bool pressed;
   };
   bool ParseScript(const std::string& script, std::vector<ScriptedKey>& keys, std::string& error);
}
