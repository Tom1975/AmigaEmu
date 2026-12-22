#pragma once

#include "AddressingMode.h"

class AMAbsolute : public AddressingMode
{
public:

   AMAbsolute();
   virtual void Init(unsigned int size, unsigned int size_to_read);

   virtual void Increment(int nb_increment);
   virtual void Decrement(int nb_increment);

   virtual unsigned char GetU8();
   virtual unsigned short GetU16();
   virtual unsigned int GetU32();
   virtual unsigned int GetEffectiveAddress();
   virtual unsigned int GetSize() { return size_; }

   virtual bool FetchComplete();
   virtual bool ReadComplete(unsigned int& address_to_read);
   virtual void AddWord(unsigned short);

   virtual bool WriteInput(unsigned int value);
   virtual bool WriteInput(AddressingMode* source);
   virtual bool WriteComplete();
   virtual unsigned short WriteNextWord(unsigned int& address_to_write);


protected:
   // Generic datas
   unsigned int size_;
   unsigned int size_fetch_;
   bool short_address_;
   unsigned int result_;
   unsigned int size_read_;
   unsigned int address_to_read_;
   unsigned int size_to_read_;
};
