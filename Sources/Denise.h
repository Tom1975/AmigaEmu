#pragma once
class StateArchive;
#include <cstddef>
#include "Bitplanes.h"
#include "DisplayFrame.h"

class Motherboard;

class Denise
{
public:
   Denise();
   virtual ~Denise();

   // Snapshot : gives every member
   void SyncState(StateArchive& archive);

   // Init
   void Init(Motherboard* motherboard, Bitplanes* bitplanes, unsigned short * diwstrt, unsigned short * diwstop )
   {
      motherboard_ = motherboard;
      bitplanes_ = bitplanes;
      diwstrt_ = diwstrt;
      diwstop_ = diwstop;

   }
   void SetDisplayFrame (DisplayFrame* frame)
   {
      frame_ = frame;
   }

   void Reset();

   //////////////////////////////////////////////
   // Various signals
   void StrEqu();
   void StrVbl();
   void StrHor();

   void TickCDACUp()
   {
      hpos_counter_++;

      // Pixel writer : Every 16 tick (pixels hires), write the buffer to screen
      if (hpos_counter_ == 8)
      {
         hpos_counter_ = 0;

         // Write 16 pixels to screen
         unsigned int pixel_buffer[16];
         GetRGB(pixel_buffer);
         frame_->Add16Pixels(pixel_buffer);
      }
   }
   void TickCDACDown();
   void SetBplDat(unsigned int bitplane_number, unsigned short data);

   // 16 hires pixels (8 lowres positions)
   void GetRGB(unsigned int * display);
   void SetData(unsigned int bitplane_number, unsigned short data);
   void SetColor(unsigned int colornumber, unsigned short data);
   unsigned short GetColor(unsigned int colornumber) const { return color_[colornumber & 0x1F]; }

   //////////////////////////////////////////////
   // Collisions between the sprites and the playfields. In the chip (Amiga patent, fig. 12) : a control register, loaded
   // from the data bus when the RGA bus gives $098, a network of gates, and a storage register of one latch per collision
   void SetClxCon(unsigned short data) { clxcon_ = data; }
   // CLXDAT : $00E on the RGA bus puts the latches on the data bus, then resets them. There is no latch for the bit 15 :
   // nothing pulls this line down, and it is read as 1 on a real machine.
   // The pixels are computed by groups of 8 : a collision can be seen up to 8 lowres pixels late
   unsigned short ReadClxDat()
   {
      const unsigned short data = clxdat_ | 0x8000;
      clxdat_ = 0;
      return data;
   }

   //////////////////////////////////////////////
   // Sprites : registers (written by the CPU, the Copper or the sprite DMA)
   void SetSpriteCtl(size_t index, unsigned short data);
   void SetSpritePos(size_t index, unsigned short data);
   void SetSpritePth(size_t index, unsigned short data);
   void SetSpritePtl(size_t index, unsigned short data);
   void SetSpriteDatA(size_t index, unsigned short data);
   void SetSpriteDatB(size_t index, unsigned short data);
   unsigned int GetSpritePointer(size_t index) const { return sprites_[index].ptr_; }

   // Sprite DMA (Agnus) : slot 0 or 1 of the given sprite on this line. Returns true if the bus is used
   bool DmaSprite(unsigned char sprite_index, unsigned char slot);

   // Horizontal position (lowres pixels, the unit of SPRxPOS and DIWSTRT) of the first pixel given by the
   // first GetRGB after the HSync. Calibrated so that the first pixel fetched at DDFSTRT $38 is at $81, the
   // DIWSTRT of a standard display
   static const int H_OFFSET = 33;

   unsigned short bplxdat_[6];   // 6 Bitplanes registers
   int nb_bitplanes_;

   void DisplayWord();
   void DisplayWordBkg();

protected:
   // Color of one pixel : playfield (raw bitplane values) and sprite color register (0 : none) of the given pair
   unsigned int PixelColor(unsigned char raw, unsigned char sprite, int pair);
   // Sprite pixel at h, shifting the sprites. Returns the color register (16-31) or 0, the pair,
   // and the sprites not transparent here (one bit each)
   unsigned char SpritePixel(int h, int& pair, unsigned char& opaque);
   // Collisions of one lowres pixel : playfields (raw bitplane values) and sprites not transparent
   void Collide(unsigned char raw, unsigned char opaque);
   static unsigned int ToRGB(unsigned short color);
   void NextWord();

   unsigned int current_line_;

   unsigned char pixel_counter_ = 0;
   unsigned short color_[32] = {};           // Registers

   // The pixels are computed 8 lowres positions at a time, after the beam : a color written meanwhile must not change
   // the pixels already passed. It waits here until the position of the beam at the time of the write
   struct ColorChange
   {
      int h;                                 // First lowres position with the new color
      unsigned char index;
      unsigned short color;
   };
   static const unsigned int MAX_COLOR_CHANGES = 16;
   ColorChange color_changes_[MAX_COLOR_CHANGES] = {};
   unsigned int nb_color_changes_ = 0;
   unsigned short shown_color_[32] = {};     // Colors at the pixel being computed
   void ApplyColorChanges(int h);
   // Raw bitplane values (6 bits) of the pixels
   unsigned char display_[16];
   unsigned char used_display_[16];
   // Last raw values out of the shifters (hires pixels), for the BPLCON1 delays (up to 30 hires pixels)
   static const unsigned int DELAY_MASK = 63;
   unsigned char delay_line_[DELAY_MASK + 1] = {};
   unsigned int delay_pos_ = 0;

   DisplayFrame* frame_;
   Bitplanes * bitplanes_;
   Motherboard* motherboard_;
   int hpos_counter_;
   int lores_h_;              // Lowres position of the next GetRGB
   unsigned short ham_color_; // HAM : color of the previous pixel
   bool in_vertical_window_;  // Current line within DIWSTRT / DIWSTOP

   unsigned short clxcon_;    // Sprites and planes used by the collisions, and value of these planes
   unsigned short clxdat_;    // Collisions since the last read

   // Register link
   unsigned short* diwstrt_;
   unsigned short* diwstop_;

   // Sprite inner data
   class Sprite
   {
   public:

      void Reset();

      unsigned int ptr_;
      unsigned short svpos_;  // start vertical pos
      unsigned short shpos_;  // start horizontal pos (lowres pixels)
      unsigned short evpos_;  // end vertical pos
      bool attached_;

      unsigned short datA_;
      unsigned short datB_;

      // Denise : armed by SPRxDATA, disarmed by SPRxCTL. The data is loaded in the shifters at HSTART
      bool armed_;
      unsigned short shift_a_;
      unsigned short shift_b_;
      int shift_count_;

      // Agnus DMA
      enum DmaState { DMA_IDLE, DMA_CONTROL, DMA_WAIT, DMA_DATA } dma_state_;
   };

   Sprite sprites_[8];

};
