#pragma once

#include <atomic>

#include "Motherboard.h"

// What is plugged on a controller port
enum class PortDevice
{
   NONE,
   MOUSE,
   JOYSTICK,
};

// Controller ports, fed by the user interface thread, read by the emulation thread
class HardwareInterface : public HardwareIO
{
public:
   HardwareInterface();
   virtual ~HardwareInterface();

   // HardwareIO Interface
   virtual unsigned char GetJoystick(unsigned int port_number);
   virtual unsigned short JoyDat0();
   virtual unsigned short JoyDat1();
   virtual bool GetPotButton(unsigned int port, bool pin_9);

   // API. Ports : 0 = port 1 (mouse), 1 = port 2 (joystick)
   void SetPortDevice(unsigned int port, PortDevice device);
   PortDevice GetPortDevice(unsigned int port) const { return port_device_[port & 1]; }
   // Joystick state : ControllerPort::UP, DOWN... FIRE2
   void SetJoystick(unsigned int port, unsigned char state);
   void SetMouvePos(int x, int y);
   // Buttons : 0 left, 1 right, 2 middle
   void MouseClick(int button, bool down);

protected:
   unsigned short JoyDat(unsigned int port);

   std::atomic<PortDevice> port_device_[2];
   std::atomic<unsigned char> joystick_[2];
   std::atomic<bool> mouse_button_[3];

   // Mouse position
   std::atomic<int> x_;
   std::atomic<int> y_;
};
