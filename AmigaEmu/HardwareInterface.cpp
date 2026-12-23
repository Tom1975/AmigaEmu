#include "HardwareInterface.h"

#include "ControllerPort.h"

HardwareInterface::HardwareInterface() : x_(0), y_(0)
{
   port_device_[0] = PortDevice::MOUSE;
   port_device_[1] = PortDevice::JOYSTICK;
   for (int i = 0; i < 2; i++)
      joystick_[i] = 0;
   for (int i = 0; i < 3; i++)
      mouse_button_[i] = false;
}

HardwareInterface::~HardwareInterface()
{
}

void HardwareInterface::SetPortDevice(unsigned int port, PortDevice device)
{
   port_device_[port & 1] = device;
   joystick_[port & 1] = 0;
}

void HardwareInterface::SetJoystick(unsigned int port, unsigned char state)
{
   joystick_[port & 1] = state;
}

// Fire button (pin 6) : 0 when pressed
unsigned char HardwareInterface::GetJoystick(unsigned int port_number)
{
   switch (port_device_[port_number & 1])
   {
   case PortDevice::MOUSE:
      return mouse_button_[0] ? 0 : 1;
   case PortDevice::JOYSTICK:
      return (joystick_[port_number & 1] & ControllerPort::FIRE) ? 0 : 1;
   default:
      return 1;
   }
}

// Mouse : right button on pin 9, middle button on pin 5. Joystick : second button on pin 9
bool HardwareInterface::GetPotButton(unsigned int port, bool pin_9)
{
   switch (port_device_[port & 1])
   {
   case PortDevice::MOUSE:
      return pin_9 ? mouse_button_[1] : mouse_button_[2];
   case PortDevice::JOYSTICK:
      return pin_9 && (joystick_[port & 1] & ControllerPort::FIRE2) != 0;
   default:
      return false;
   }
}

void HardwareInterface::SetMouvePos(int x, int y)
{
   x_ = x;
   y_ = y;
}

void HardwareInterface::MouseClick(int button, bool down)
{
   if (button >= 0 && button < 3)
      mouse_button_[button] = down;
}

unsigned short HardwareInterface::JoyDat(unsigned int port)
{
   switch (port_device_[port])
   {
   case PortDevice::MOUSE:
      return static_cast<unsigned short>(((y_ & 0xFF) << 8) | (x_ & 0xFF));
   case PortDevice::JOYSTICK:
      return ControllerPort::JoyDat(joystick_[port]);
   default:
      return 0;
   }
}

unsigned short HardwareInterface::JoyDat0()
{
   return JoyDat(0);
}

unsigned short HardwareInterface::JoyDat1()
{
   return JoyDat(1);
}
