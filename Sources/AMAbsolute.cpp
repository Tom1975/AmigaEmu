#include "AMAbsolute.h"

///////////////////////////////////////////////////////////////
// Addressing mode : Absolute
AMAbsolute::AMAbsolute() : size_to_read_(0)
{
}

// 
void AMAbsolute::Init(unsigned int size, unsigned int size_to_read)
{
   size_ = size_to_read;
   size_fetch_ = size;//
   short_address_ = (size == 1);
   
   result_ = 0;
   size_read_ = 0;
   address_to_read_ = 0;

   switch (size_)
   {
   case Byte: size_to_read_ = 1; operand_size_ = Byte; break;
   case Word: size_to_read_ = 1; operand_size_ = Word; break;
   case Long: size_to_read_ = 2; operand_size_ = Long; break;
   }
}

void AMAbsolute::Increment(int nb_increment)
{
   // MOVEM : go after the words already read
   address_to_read_ += (sizeof(unsigned short))*size_read_;
   size_read_ = 0;
}

void AMAbsolute::Decrement(int nb_increment)
{
   // Reinit the size read
   size_read_ = 0;
   address_to_read_ -= (sizeof(unsigned short))*size_read_;
}


//////////////////
// Get value
unsigned char AMAbsolute::GetU8()
{
   return (unsigned char)result_ & 0xFF;
}

unsigned short AMAbsolute::GetU16()
{
   return (unsigned short)result_ & 0xFFFF;
}

unsigned int AMAbsolute::GetU32()
{
   return result_;
}

unsigned int AMAbsolute::GetEffectiveAddress()
{
   return address_to_read_;
}

//////////////////
// Fetch needed ?
bool AMAbsolute::FetchComplete()
{
   return size_fetch_ == 0;
}

bool AMAbsolute::ReadComplete(unsigned int& address_to_read)
{
   address_to_read = address_to_read_ + size_read_ * (sizeof(unsigned short));
   return size_read_ == size_to_read_;
}
void AMAbsolute::AddWord(unsigned short value)
{
   if (size_fetch_ > 0)
   {
      size_fetch_--;
      address_to_read_ <<= 16;
      address_to_read_ |= value;
      // A short address is sign extended : $8000-$FFFF is the top of the memory map
      if (short_address_) address_to_read_ = static_cast<unsigned int>(static_cast<short>(value));
   }
   else
   {
      if (size_ == Byte)
      {
         result_ |= value & 0xFF;
         size_read_++;
      }
      else if (size_read_++ < size_)
      {
         result_ <<= 16;
         result_ |= value;
      }
   }
}
//////////////////
// Write 
//////////////////
// Write 
bool AMAbsolute::WriteInput(unsigned int value)
{
   input_ = value;
   switch (size_)
   {
   case 0:
      written_input_ = 1;
      break;
   case 1:
      written_input_ = 1;
      break;
   case 2:
      written_input_ = 2;
      break;
   }
   return true;

}

bool AMAbsolute::WriteInput(AddressingMode* source)
{
   // Ok, prepare to write :
   // - size words
   
   // - input
   switch (source->GetSize())
   {
   case 0:
      written_input_ = 1;
      input_ = source->GetU8();
      break;
   case 1:
      written_input_ = 1;
      input_ = source->GetU16();
      break;
   case 2:
      written_input_ = 2;
      input_ = source->GetU32();
      break;
   }
   
   return true;
}

bool AMAbsolute::WriteComplete()
{
   return written_input_ == 0;
}
unsigned short AMAbsolute::WriteNextWord(unsigned int& address_to_write)
{
   address_to_write = address_to_read_;
   written_input_--;
   address_to_read_ += 2;
   return input_ >> (written_input_ * 16);
   
}
