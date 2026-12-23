#pragma once

#include "Motherboard.h"

#define SWAP_UINT32(x) (((x) >> 24) | (((x) & 0x00FF0000) >> 8) | (((x) & 0x0000FF00) << 8) | ((unsigned int)(x) << 24))
#define SWAP_UINT16(x) (((x) >> 8) | ((x) << 8))



class HardwareInterface : public HardwareIO
{
public:
   HardwareInterface()
   {}
   virtual ~HardwareInterface()
   {

   }

   virtual unsigned char GetJoystick(unsigned int port_number)
   {
      return 0;
   }

   virtual unsigned short JoyDat0() { return 0; }
   virtual unsigned short JoyDat1() { return 0; }
   virtual bool GetPotButton(unsigned int port, bool pin_9) { return pot_button_[port & 1][pin_9 ? 1 : 0]; }

   // Buttons pressed on the POT lines : [port][pin 9]
   bool pot_button_[2][2] = {};


protected:
};

class MOCFramebuffer : public DisplayFrame
{
public:
   // Get Frame buffer
   virtual unsigned int * GetFrameBuffer(unsigned int line)
   {
      return LineBuffer;
   }
   virtual void HSync()
   {

   }

   virtual void Add16Pixels(unsigned int*)
   {

   }

   virtual  void VSync()
   {

   }

protected:
   unsigned int LineBuffer[1024];

};


class TestEngineCpu
{
public:
   TestEngineCpu();
   virtual ~TestEngineCpu();

   M68k* Get68k() { return motherboard_->GetCpu(); }
   Motherboard* GetMotherboard() { return motherboard_; }
   HardwareInterface* GetHardware() { return &hardware_interface_; }
   Bus* GetBus() { return motherboard_->GetBus(); }
   unsigned char* GetRam() { return motherboard_->GetBus()->GetRam(); }

   unsigned int RunOpcode(const unsigned char* buffer_to_run, unsigned int size_of_buffer, unsigned int tick);
   unsigned int RunMoreOpcode(unsigned int tick);

   bool TestOpcodeWordD2(const unsigned char opcode[2], unsigned int reg_in, unsigned short sr_in, unsigned int reg_out, unsigned short sr_out);
   bool TestOpcodeWordD1_D2(const unsigned char opcode[2], unsigned int reg_in, unsigned int reg_in2, unsigned short sr_in, unsigned int reg_out, unsigned short sr_out);

protected:
   Motherboard * motherboard_;
   MOCFramebuffer framebuffer_;
   HardwareInterface hardware_interface_;
};
