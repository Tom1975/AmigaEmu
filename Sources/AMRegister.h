#pragma once

#include "AddressingMode.h"

class AMRegister : public AddressingMode
{
public:

   AMRegister(unsigned int* registers, unsigned int * pc, bool address, unsigned int* usp, unsigned int *ssp, unsigned short *sr);
   virtual void Init(unsigned int reg_number, unsigned int size);
   // The value is latched when the operand is read
   virtual void Init() { value_ = *current_register_; }
   void Latch(unsigned int value) { value_ = value; }
   // MOVEM.W : a word loaded in a data register is sign extended
   void SetSignExtend(bool sign_extend) { sign_extend_ = sign_extend; }

   virtual void Increment(int nb_increment);
   virtual void Decrement(int nb_increment);
   
   virtual unsigned char GetU8();
   virtual unsigned short GetU16();
   virtual unsigned int GetU32();
   virtual unsigned int GetEffectiveAddress();
   virtual unsigned int GetSize() { return size_; }

   virtual bool WriteInput(unsigned int value);
   virtual bool FetchComplete();
   virtual bool ReadComplete(unsigned int& address_to_read);
   virtual void AddWord(unsigned short);

   virtual bool WriteInput(AddressingMode* source);
   virtual bool WriteComplete();
   virtual unsigned short WriteNextWord(unsigned int& address_to_write);


   virtual bool IsDataRegister() { return type_address_==false; }
   virtual bool IsAddressRegister() { return type_address_ == true; }

protected: 
   // Generic datas
   unsigned int* registers_;
   unsigned int * pc_;
   unsigned int * usp_;
   unsigned int * ssp_;
   unsigned short * sr_;

   // Current usage
   unsigned int* current_register_;
   unsigned int register_number_;
   unsigned int size_;
   bool type_address_;
   bool sign_extend_;
   unsigned int value_;
};

