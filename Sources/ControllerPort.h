#pragma once

// Digital joystick on a controller port
namespace ControllerPort
{
   // State of a joystick : directions and buttons pressed
   enum : unsigned char
   {
      UP = 0x01,
      DOWN = 0x02,
      LEFT = 0x04,
      RIGHT = 0x08,
      FIRE = 0x10,      // Pin 6 : CIA-A PA6 (port 1) / PA7 (port 2)
      FIRE2 = 0x20,     // Pin 9 : POT line Y
   };

   // JOYxDAT of a joystick : right = X1, left = Y1, down = X1 xor X0, up = Y1 xor Y0
   inline unsigned short JoyDat(unsigned char state)
   {
      const unsigned short right = (state & RIGHT) ? 1 : 0;
      const unsigned short left = (state & LEFT) ? 1 : 0;
      const unsigned short down = (state & DOWN) ? 1 : 0;
      const unsigned short up = (state & UP) ? 1 : 0;
      return static_cast<unsigned short>((right << 1) | (right ^ down) | (left << 9) | ((left ^ up) << 8));
   }
}
