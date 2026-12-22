#include "DMAControl.h"

DMAControl::DMAControl()
{
   Reset();
}

DMAControl::~DMAControl()
{

}

void DMAControl::Reset()
{
   dmacon_ = 0;
}

void DMAControl::Dmacon(unsigned short data)
{
   //
   // Writable bits : 0-10. BZERO (13) and BBUSY (14) are read only status bits.
   if (data & 0x8000)
      dmacon_ |= (data & 0x07FF);
   else
      dmacon_ &= ~(data & 0x07FF);
}