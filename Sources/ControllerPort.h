#pragma once

#include <algorithm>
#include <cmath>

// Digital joystick or mouse on a controller port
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

   // JOYxDAT of a mouse. Its two wheels send two square waves in quadrature for each direction ; Denise counts their
   // edges, up or down, in two counters of 8 bits (Y7-Y0, X7-X0) that wrap around. Programs read them once per frame and
   // only use the difference : any movement of less than 128 counts is seen, where the pointer is does not matter
   inline unsigned short MouseDat(int x, int y)
   {
      return static_cast<unsigned short>(((y & 0xFF) << 8) | (x & 0xFF));
   }

   // Stick of a game controller (position from -1 to 1) used as a mouse : counts per second on one axis, for a full
   // speed given in counts per second. Still in the middle, slow near it, to aim. other : position on the other axis
   inline float StickToMouse(float axis, float other, float full_speed)
   {
      const float DEAD_ZONE = 0.15f;
      const float length = std::sqrt(axis * axis + other * other);
      if (length <= DEAD_ZONE)
         return 0;
      const float push = std::min((length - DEAD_ZONE) / (1 - DEAD_ZONE), 1.0f);
      return axis / length * push * push * full_speed;
   }
}
