#include "Bitplanes.h"
#include "StateArchive.h"
#include "Motherboard.h"


Bitplanes::Bitplanes() : bplcon0_(0), bplcon1_(0), bplcon2_(0), bpl1mod_(0), bpl2mod_(0), bplxpt_{},
   in_windows_(false), motherboard_(nullptr), nb_bitplanes_(0), dmacon_(nullptr),
   bitplane_fetch_(false), bitplane_fetch_count_(0), modulo_pending_(false)
{
   Reset();
}

Bitplanes::~Bitplanes()
{

}

void Bitplanes::Reset()
{
   in_windows_ = false;
   bitplane_fetch_ = false;
   bitplane_fetch_count_ = 0;
   modulo_pending_ = false;
}

//////////////////////////////////////////////
// 
void Bitplanes::SetDmaCon(DMAControl* dmacon)
{
   dmacon_ = dmacon;
}


////////////////////////////////
// Tick - 28Mhz
void Bitplanes::Tick()
{
   
}

void Bitplanes::NewLine()
{
   // DMA stopped before the end of the line
   AddModulo();
}

void Bitplanes::AddModulo()
{
   if (!modulo_pending_) return;
   modulo_pending_ = false;
   for (int i = 0; i < nb_bitplanes_; i++)
   {
      bplxpt_[i] += (i&1)?(short)bpl2mod_: (short)bpl1mod_;
   }
}

bool Bitplanes::DmaTick(unsigned int dmatick)
{
   if ((dmacon_->dmacon_ & 0x300) == 0x300 && nb_bitplanes_ > 0)
   {
      // Check : Bitplane is on, and position is winthin the display window
      int bitplane = -1;
      bool display = true;
      if (!bitplane_fetch_)
      {
         display = motherboard_->GetAgnus()->WithinWindow(bplcon0_ & 0x8000, bitplane_fetch_);
         bitplane_fetch_count_ = 0;
         if (!bitplane_fetch_)
            AddModulo();
      }
         

      if (nb_bitplanes_ > 0 && bitplane_fetch_)
      {
         /*if (in_windows_ == false && (dmatick & 0x7) == 1)
            in_windows_ = true;
         if (in_windows_)*/
         {
            switch (bitplane_fetch_count_++ & 0x7)
            {
            case 1:        // 4 lowres - 2 hires
               if (nb_bitplanes_ >= 4 && (bplcon0_ & 0x8000) == 0)
               {
                  bitplane = 3;
               }
               else if (nb_bitplanes_ >= 2 && (bplcon0_ & 0x8000))
               {
                  bitplane = 1;
               }

               break;
            case 2:        // 6 lowres - 3 hires
               if (nb_bitplanes_ >= 6 && (bplcon0_ & 0x8000) == 0)
               {
                  bitplane = 5;
               }
               else if (nb_bitplanes_ >= 3 && (bplcon0_ & 0x8000))
               {
                  bitplane = 2;
               }

               break;
            case 3:        // 2 lowres - 1 hires
               if (nb_bitplanes_ >= 2 && (bplcon0_ & 0x8000) == 0)
               {
                  bitplane = 1;
               }
               else if (nb_bitplanes_ >= 1 && (bplcon0_ & 0x8000))
               {
                  bitplane = 0;
                  // Fetch end
                  bitplane_fetch_ = false;
               }

               break;
            case 0:        // 4 hires
            case 4:        // 4 hires
               if (nb_bitplanes_ >= 4 && (bplcon0_ & 0x8000))
               {
                  bitplane = 3;
               }

               break;
            case 5:        //3 lowres - 2 hires
               if (nb_bitplanes_ >= 3 && (bplcon0_ & 0x8000) == 0)
               {
                  bitplane = 2;
               }
               else if (nb_bitplanes_ >= 2 && (bplcon0_ & 0x8000))
               {
                  bitplane = 1;
               }
               break;
            case 6:        //5 lowres - 3 hires
               if (nb_bitplanes_ >= 5 && (bplcon0_ & 0x8000) == 0)
               {
                  bitplane = 4;
               }
               else if (nb_bitplanes_ >= 3 && (bplcon0_ & 0x8000))
               {
                  bitplane = 2;
               }
               break;
            case 7:        //1 lowres - 1 hires
               if (nb_bitplanes_ >= 1)
               {
                  bitplane = 0;
                  // Fetch end
                  bitplane_fetch_ = false;
               }
               break;
            default: return false;
            }

            if (bitplane == -1)
            {
               return false;
            }

            // The display window is applied by Denise
            motherboard_->GetDenise()->SetBplDat(bitplane, motherboard_->Read16(bplxpt_[bitplane]));
            bplxpt_[bitplane] += 2;
            modulo_pending_ = true;
         }
      }
      else
      {
         in_windows_ = false;
         return false;
      }

      // If last bitplane, prepare data for denise
      return true;

   }
   return false;
}

////////////////////////////////
// Control
void Bitplanes::SetCon0(unsigned short data)
{
   bplcon0_ = data;   
   nb_bitplanes_ = ((bplcon0_ & 0x7000) >> 12);
   if (nb_bitplanes_ > 6) nb_bitplanes_ = 6;      // BPU=7 is not a valid OCS value (bplxpt_[6])
   motherboard_->GetDenise()->nb_bitplanes_ = nb_bitplanes_;
}

void Bitplanes::SetCon1(unsigned short data)
{
   bplcon1_ = data;
}

void Bitplanes::SetCon2(unsigned short data)
{
   bplcon2_ = data;
}

////////////////////////////////
// Data


////////////////////////////////
// Color


// affichage : 
// De DDFSTRT a DDFSTOP, on affiche via le DMA, les bitplanes

/////////////////////////////////////////////////////////////////////////////
// Snapshot
void Bitplanes::SyncState(StateArchive& archive)
{
   archive.Tag(0x42504C30);      // BPL0
   archive.Sync(bplcon0_, bplcon1_, bplcon2_, bpl1mod_, bpl2mod_, bplxpt_, in_windows_, nb_bitplanes_, bitplane_fetch_,
      bitplane_fetch_count_, modulo_pending_);
}
