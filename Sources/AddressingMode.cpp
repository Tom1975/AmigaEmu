#include "AddressingMode.h"

unsigned int AddressingMode::word_to_fetch_[3] = 
{
   1, 1, 2
};

unsigned int AddressingMode::mask_msb_[3]=
{
   0x80, 0x8000, 0x80000000
};


void AddressingMode::Complete()
{
   
}

void AddressingMode::Init()
{

}

bool AddressingMode::WriteInput(unsigned int value)
{
   input_ = value;
   return true;
}
