#pragma once


class HardwareIO
{
public:

   virtual unsigned char GetJoystick(unsigned int port_number) = 0;

   virtual unsigned short JoyDat0() = 0;
   virtual unsigned short JoyDat1() = 0;

   // Buttons on the POT lines of a port (0 : mouse / port 1, 1 : port 2) : pin 5 (X, middle button),
   // pin 9 (Y, right button / second fire button). true : pressed, the line is pulled low
   virtual bool GetPotButton(unsigned int port, bool pin_9) { return false; }

};

