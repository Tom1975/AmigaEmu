#include "AMRegister.h"

///////////////////////////////////////////////////////////////
// Addressing mode : Register
AMRegister::AMRegister(unsigned int* registers, unsigned int * pc, bool address, unsigned int* usp, unsigned int* ssp, unsigned short* sr):
   registers_(registers), pc_(pc), type_address_(address), usp_(usp), ssp_(ssp), sr_(sr)
{  
}

// 
void AMRegister::Init(unsigned int reg_number, unsigned int size)
{
   register_number_ = reg_number;
   size_ = size;

   switch (size)
   {
   case 0:operand_size_ = Byte; break;
   case 1:operand_size_ = Word; break;
   case 2:operand_size_ = Long; break;
   }

   if (register_number_ < 7 || !type_address_)
   {
      current_register_ = &registers_[register_number_];
   }
   else
   {
      if (*sr_ & 0x2000)
      {
         current_register_ = ssp_;
      }
      else
      {
         current_register_ = usp_;
      }
   }
   sign_extend_ = false;
   Init();
}

void AMRegister::Increment(int nb_increment)
{
   // No used !
}

void AMRegister::Decrement(int nb_increment)
{
   // No used !
}

//////////////////
// Get value
unsigned char AMRegister::GetU8()
{
   return (unsigned char)value_ & 0xFF;
}

unsigned short AMRegister::GetU16()
{
   return (unsigned short)value_ & 0xFFFF;
}

unsigned int AMRegister::GetU32()
{
   return value_;
}

unsigned int AMRegister::GetEffectiveAddress()
{
   // Not used ?
   return *current_register_;
}


//////////////////
// Fetch needed ?
bool AMRegister::FetchComplete()
{
   return true;
}

bool AMRegister::ReadComplete(unsigned int& address_to_read)
{
   return true;
}
void AMRegister::AddWord(unsigned short)
{
   // NO USE !
}

bool AMRegister::WriteInput(unsigned int value)
{
   switch (size_)
   {
   case 0: // Byte
      *current_register_ &= 0xFFFFFF00;
      *current_register_ |= value & 0xFF;
      break;
   case 1: // Word
      if (type_address_)
      {
         *current_register_ = value;
      }
      else
      {
         *current_register_ &= 0xFFFF0000;
         *current_register_ |= value & 0xFFFF;

      }

      break;
   case 2: // long
      *current_register_ = value;
      break;
   }
   value_ = *current_register_;
   return false;
}

//////////////////
// Write 
bool AMRegister::WriteInput(AddressingMode* source)
{
   switch (size_)
   {
   case 0: // Byte
   {
      unsigned char tmp = source->GetU8();
      *current_register_ &= 0xFFFFFF00;
      *current_register_ |= tmp;
      break;
   }
   case 1: // Word
      if (type_address_ || sign_extend_)
      {
         unsigned long src = source->GetU16();
         // Sign extension !
         if (src & 0x8000) src |= 0xFFFF0000;
         *current_register_ = src;
      }
      else
      {
         unsigned short tmp = source->GetU16();
         *current_register_ &= 0xFFFF0000;
         *current_register_ |= tmp;
      }
      
      break;
   case 2: // long
      *current_register_ = source->GetU32();
      break;
   }
   value_ = *current_register_;
   return false;
}

bool AMRegister::WriteComplete()
{
   return true;
}
unsigned short AMRegister::WriteNextWord(unsigned int& address_to_write)
{
   // Nothing to do : Write is done in WriteInput...
   return 0;
}
