#include "Denise.h"
#include "StateArchive.h"
#include "Motherboard.h"
#include <string.h>
#include <utility>

//#define COLOR2RGB(col) (unsigned int)((((col>>8)&0xF) << 20) + (((col>>4)&0xF) << 12) + ((col&0xF)<<4))
#define COLOR2RGB(col) (unsigned int)( (((col>>8)&0xF) << 20)+(((col>>8)&0xF) << 16) + (((col>>4)&0xF) << 12)+(((col>>4)&0xF) << 8) + ((col&0xF)<<4)+((col&0xF)))


namespace
{
   const int HSYNC_HPOS = 18;       // Color clock of the HSync (Agnus)
   const int CCK_PER_LINE = 227;
   const int NEXT_LINE = 1024;      // After every position of a line
}

Denise::Denise() : frame_(nullptr), hpos_counter_(0), lores_h_(0), ham_color_(0), in_vertical_window_(false),
   clxcon_(0), clxdat_(0), diwstrt_(nullptr), diwstop_(nullptr), bitplanes_(nullptr), current_line_(0), motherboard_(nullptr),
   nb_bitplanes_(0), bplxdat_{}, display_{}, used_display_{}
{
   Reset();
   for (size_t i = 0; i < 8; i++)
   {
      sprites_[i].Reset();
   }
}

Denise::~Denise()
{

}

void Denise::Reset()
{
   memset(color_, 0, sizeof(color_));
   memset(shown_color_, 0, sizeof(shown_color_));
   nb_color_changes_ = 0;
   pixel_counter_ = 0;
   hpos_counter_ = 0;
   lores_h_ = 0;
   ham_color_ = 0;
   current_line_ = 0;
   clxcon_ = 0;
   clxdat_ = 0;
   memset(display_, 0, sizeof(display_));
   memset(used_display_, 0, sizeof(used_display_));
   for (size_t i = 0; i < 8; i++)
      sprites_[i].Reset();
}

////////////////////////////////
// Signals (Strobe)
void Denise::StrEqu()
{
   hpos_counter_ = 0;
}

void Denise::StrVbl()
{
   hpos_counter_ = 0;
   current_line_ = 0;
}

void Denise::StrHor()
{
   hpos_counter_ = 0;
   lores_h_ = 0;
   // The end of the line before is in the blanking
   ApplyColorChanges(NEXT_LINE);

   // Vertical display window : VSTART included, VSTOP excluded (V8 of VSTOP is the inverse of V7)
   const unsigned int vpos = motherboard_ != nullptr ? motherboard_->GetAgnus()->GetVerticalPos() : 0;
   const unsigned int vstart = *diwstrt_ >> 8;
   unsigned int vstop = *diwstop_ >> 8;
   if ((vstop & 0x80) == 0)
      vstop |= 0x100;
   in_vertical_window_ = vpos >= vstart && vpos < vstop;
   ham_color_ = color_[0];
   memset(delay_line_, 0, sizeof(delay_line_));
   current_line_++;
}

////////////////////////////////
// Clock ticks
/*void Denise::TickCDACUp()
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
   // Then refresh from ready buffer.
}*/

void Denise::TickCDACDown()
{

}

unsigned int Denise::ToRGB(unsigned short col)
{
   return COLOR2RGB(col);
}

////////////////////////////////
// Sprites : one lowres position. All the active sprites shift ; the one in front (lowest number) gives the color
unsigned char Denise::SpritePixel(int h, int& pair, unsigned char& opaque)
{
   unsigned char bits[8];
   opaque = 0;
   for (int i = 0; i < 8; i++)
   {
      Sprite& sprite = sprites_[i];
      if (sprite.armed_ && h == sprite.shpos_)
      {
         sprite.shift_a_ = sprite.datA_;
         sprite.shift_b_ = sprite.datB_;
         sprite.shift_count_ = 16;
      }
      bits[i] = 0;
      if (sprite.shift_count_ > 0)
      {
         bits[i] = static_cast<unsigned char>(((sprite.shift_a_ >> 15) & 1) | ((sprite.shift_b_ >> 14) & 2));
         sprite.shift_a_ <<= 1;
         sprite.shift_b_ <<= 1;
         sprite.shift_count_--;
         if (bits[i] != 0)
            opaque |= 1 << i;
      }
   }
   if (opaque == 0)
      return 0;

   for (int p = 0; p < 4; p++)
   {
      const unsigned char even = bits[p * 2];
      const unsigned char odd = bits[p * 2 + 1];
      if (sprites_[p * 2 + 1].attached_)
      {
         // Attached : 4 bits, colors 16-31
         const unsigned char value = static_cast<unsigned char>(even | (odd << 2));
         if (value != 0)
         {
            pair = p;
            return static_cast<unsigned char>(16 + value);
         }
      }
      else if (even != 0 || odd != 0)
      {
         pair = p;
         return static_cast<unsigned char>(16 + p * 4 + (even != 0 ? even : odd));
      }
   }
   return 0;
}

////////////////////////////////
// Collisions. The gates are on the outputs of the shifters (bitplane bus and sprite bus), before the priority logic
// and the color registers : what is hidden collides too. For each pixel, a first row of NAND gates decodes the lines
// of the two buses with those of CLXCON, a second row sets the latches of CLXDAT. A latch stays set until the read
void Denise::Collide(unsigned char raw, unsigned char opaque)
{
   // One comparator per plane : the line of the plane against its MVBP (bits 0-5). ENBP (bits 6-11) at 0 forces its
   // output to "equal", so with no plane enabled nothing can prevent the match.
   // Playfield 1 is the odd planes, playfield 2 the even ones, in single playfield too
   const unsigned char different = static_cast<unsigned char>((raw ^ clxcon_) & (clxcon_ >> 6) & 0x3F);
   const bool pf2 = (different & 0x2A) == 0;
   const bool pf1 = (different & 0x15) == 0;
   if (pf1 && pf2)
      clxdat_ |= 0x0001;

   if (opaque == 0)
      return;

   // The two bits of a sprite are ORed (0 : transparent), then the two sprites of a pair. An AND with ENSP (bits 12-15)
   // cuts the odd one, so the two sprites of a pair give one line and cannot collide with each other
   unsigned int pairs = 0;
   for (int p = 0; p < 4; p++)
   {
      const unsigned int used = (clxcon_ & (0x1000 << p)) ? 3 : 1;
      if ((opaque >> (p * 2)) & used)
         pairs |= 1 << p;
   }

   // Not in the manual, but measured on real machines (vAmiga and WinUAE do the same) : without DBLPF, the sprites
   // collide with playfield 1 only where playfield 2 matches. The gates that do it are not documented
   const bool dual = (bitplanes_->bplcon0_ & 0x400) != 0;
   if (pf1 && (pf2 || dual))
      clxdat_ |= pairs << 1;
   if (pf2)
      clxdat_ |= pairs << 5;

   // Bits 9-14 : 0-1, 0-2, 0-3, 1-2, 1-3, 2-3
   unsigned short bit = 0x0200;
   for (int a = 0; a < 3; a++)
   {
      for (int b = a + 1; b < 4; b++, bit <<= 1)
      {
         if (((pairs >> a) & 1) && ((pairs >> b) & 1))
            clxdat_ |= bit;
      }
   }
}

////////////////////////////////
// One pixel : playfield(s) and sprite, with the priorities of BPLCON2
unsigned int Denise::PixelColor(unsigned char raw, unsigned char sprite, int pair)
{
   const unsigned short bplcon0 = bitplanes_->bplcon0_;
   const unsigned short bplcon2 = bitplanes_->bplcon2_;
   const int pf1_priority = bplcon2 & 0x7;        // Sprite pairs below this value are in front of playfield 1
   const int pf2_priority = (bplcon2 >> 3) & 0x7;

   if (bplcon0 & 0x400)
   {
      // Dual playfield : odd planes are playfield 1 (colors 0-7), even planes playfield 2 (colors 8-15)
      const unsigned char pf1 = static_cast<unsigned char>((raw & 1) | ((raw >> 1) & 2) | ((raw >> 2) & 4));
      const unsigned char pf2 = static_cast<unsigned char>(((raw >> 1) & 1) | ((raw >> 2) & 2) | ((raw >> 3) & 4));
      struct { unsigned char value; unsigned char color; int priority; } layers[2] = {
         { pf1, pf1, pf1_priority },
         { pf2, static_cast<unsigned char>(pf2 + 8), pf2_priority },
      };
      if (bplcon2 & 0x40)
      {
         // PF2PRI : playfield 2 in front
         std::swap(layers[0], layers[1]);
      }
      for (auto& layer : layers)
      {
         if (sprite != 0 && pair < layer.priority)
            return ToRGB(shown_color_[sprite]);
         if (layer.value != 0)
            return ToRGB(shown_color_[layer.color]);
      }
      return ToRGB(shown_color_[sprite != 0 ? sprite : 0]);
   }

   const unsigned char index = static_cast<unsigned char>(raw & ((1 << nb_bitplanes_) - 1));
   unsigned short color;
   if ((bplcon0 & 0x800) && nb_bitplanes_ >= 5)
   {
      // Hold And Modify : planes 5-6 select a register, or modify blue, red or green of the previous pixel
      const unsigned short value = index & 0xF;
      switch ((index >> 4) & 3)
      {
      case 0: ham_color_ = shown_color_[value]; break;
      case 1: ham_color_ = static_cast<unsigned short>((ham_color_ & 0xFF0) | value); break;
      case 2: ham_color_ = static_cast<unsigned short>((ham_color_ & 0x0FF) | (value << 8)); break;
      case 3: ham_color_ = static_cast<unsigned short>((ham_color_ & 0xF0F) | (value << 4)); break;
      }
      color = ham_color_;
   }
   else if (index >= 32)
   {
      // Extra Half Brite
      color = (shown_color_[index & 0x1F] >> 1) & 0x777;
   }
   else
   {
      color = shown_color_[index];
   }

   // Single playfield : PF2P gives the priority against the sprites
   if (sprite != 0 && (index == 0 || pair < pf2_priority))
      return ToRGB(shown_color_[sprite]);
   return ToRGB(color);
}

////////////////////////////////
// RGB : 16 hires pixels, 8 lowres positions. The playfield is shown within the display window only
// (DIWSTRT / DIWSTOP, horizontal positions in the unit of the sprites).
// A word written by the bitplane DMA goes to the shifters at the next 16 pixels boundary, and is shown once
void Denise::GetRGB(unsigned int * display)
{
   const int h = lores_h_ + H_OFFSET;
   lores_h_ += 8;

   const int hstart = *diwstrt_ & 0xFF;
   const int hstop = 0x100 | (*diwstop_ & 0xFF);

   // Raw values out of the shifters, one per hires pixel
   if ((bitplanes_->bplcon0_ & 0x8000) == 0)
   {
      // The shifters are loaded at fixed positions of the line, whatever was displayed before (high resolution...)
      pixel_counter_ = static_cast<unsigned char>((h - H_OFFSET) & 8);
      for (int i = 0; i < 8; i++)
      {
         const unsigned char raw = used_display_[pixel_counter_++];
         delay_line_[(delay_pos_ + i * 2) & DELAY_MASK] = raw;
         delay_line_[(delay_pos_ + i * 2 + 1) & DELAY_MASK] = raw;
      }
      if (pixel_counter_ >= 16)
         NextWord();
   }
   else
   {
      for (int i = 0; i < 16; i++)
         delay_line_[(delay_pos_ + i) & DELAY_MASK] = used_display_[i];
      NextWord();
   }

   // BPLCON1 : the odd planes (playfield 1) are delayed by PF1H, the even ones by PF2H, in lowres pixels
   const unsigned short bplcon1 = bitplanes_->bplcon1_;
   const unsigned int delay_1 = (bplcon1 & 0xF) * 2;
   const unsigned int delay_2 = ((bplcon1 >> 4) & 0xF) * 2;

   // A sprite pixel covers two hires pixels
   for (int i = 0; i < 8; i++)
   {
      if (nb_color_changes_ > 0)
         ApplyColorChanges(h + i);
      int pair = 0;
      unsigned char opaque = 0;
      unsigned char sprite = SpritePixel(h + i, pair, opaque);
      const bool visible = in_vertical_window_ && h + i >= hstart && h + i < hstop;
      if (!visible)
         sprite = 0;
      for (int k = 0; k < 2; k++)
      {
         const unsigned int pos = delay_pos_ + i * 2 + k;
         unsigned char raw = (delay_line_[(pos - delay_1) & DELAY_MASK] & 0x15)
            | (delay_line_[(pos - delay_2) & DELAY_MASK] & 0x2A);
         if (!visible)
            raw = 0;
         else if (k == 0)
            Collide(raw, opaque);      // Clocked by the lowres pixels (7 MHz), in high resolution too. Not out of the
                                       // display window, whose comparators cut the planes and the sprites
         display[i * 2 + k] = PixelColor(raw, sprite, pair);
      }
   }
   delay_pos_ += 16;
}

// The shifters take the last word fetched, or zeros
void Denise::NextWord()
{
   pixel_counter_ = 0;
   memcpy(used_display_, display_, sizeof(used_display_));
   memset(display_, 0, sizeof(display_));
}

void Denise::SetBplDat(unsigned int bitplane_number, unsigned short data)
{
   bplxdat_[bitplane_number] = data;
   if (bitplane_number == 0)
   {
      // End :
      DisplayWord();
   }
}

void Denise::SetData(unsigned int bitplane_number, unsigned short data)
{
   SetBplDat(bitplane_number, data);
}

void Denise::DisplayWord()
{
   for (int i = 0; i < 16; i++)
   {
      unsigned char raw = 0;
      for (int j = 0; j < nb_bitplanes_ && j < 6; j++)
         raw |= ((bplxdat_[j] >> (15 - i)) & 0x1) << j;
      display_[i] = raw;
   }
}

void Denise::DisplayWordBkg()
{
   memset(display_, 0, sizeof(display_));
}

void Denise::SetColor(unsigned int colornumber, unsigned short data)
{
   color_[colornumber & 0x1F] = data & 0xFFF;

   // 2 lowres pixels per color clock. The start of the counter is still on the line before, until the HSync
   int hpos = motherboard_ != nullptr ? static_cast<int>(motherboard_->GetAgnus()->GetHorizontalPos()) : 0;
   if (hpos < HSYNC_HPOS)
      hpos += CCK_PER_LINE;
   if (nb_color_changes_ == MAX_COLOR_CHANGES)
      ApplyColorChanges(color_changes_[0].h);
   color_changes_[nb_color_changes_++] = { hpos * 2, static_cast<unsigned char>(colornumber & 0x1F), color_[colornumber & 0x1F] };
}

// Colors written until the position h
void Denise::ApplyColorChanges(int h)
{
   unsigned int done = 0;
   while (done < nb_color_changes_ && color_changes_[done].h <= h)
   {
      shown_color_[color_changes_[done].index] = color_changes_[done].color;
      done++;
   }
   if (done == 0)
      return;
   for (unsigned int i = done; i < nb_color_changes_; i++)
      color_changes_[i - done] = color_changes_[i];
   nb_color_changes_ -= done;
}

////////////////////////////////
// Sprite DMA (Agnus) : two slots per sprite and per line. Control words on the first line after the vertical
// blanking and on the VSTOP line, data words from VSTART to VSTOP - 1
bool Denise::DmaSprite(unsigned char index, unsigned char slot)
{
   const unsigned int FIRST_LINE = 25;
   Sprite& sprite = sprites_[index];
   const unsigned int vpos = motherboard_->GetAgnus()->GetVerticalPos();
   if (vpos < FIRST_LINE)
      return false;

   if (slot == 0)
   {
      if (vpos == FIRST_LINE)
         sprite.dma_state_ = Sprite::DMA_CONTROL;
      else if (sprite.dma_state_ != Sprite::DMA_CONTROL)
      {
         if (vpos == sprite.evpos_)
            sprite.dma_state_ = Sprite::DMA_CONTROL;
         else if (vpos == sprite.svpos_)
            sprite.dma_state_ = Sprite::DMA_DATA;
      }
   }

   if ((motherboard_->GetDmaControl()->dmacon_ & 0x220) != 0x220)
      return false;

   switch (sprite.dma_state_)
   {
   case Sprite::DMA_CONTROL:
   {
      const unsigned short data = motherboard_->Read16(sprite.ptr_);
      sprite.ptr_ = (sprite.ptr_ + 2) & 0x7FFFE;
      if (slot == 0)
         SetSpritePos(index, data);
      else
      {
         SetSpriteCtl(index, data);
         sprite.dma_state_ = Sprite::DMA_WAIT;
      }
      return true;
   }
   case Sprite::DMA_DATA:
   {
      const unsigned short data = motherboard_->Read16(sprite.ptr_);
      sprite.ptr_ = (sprite.ptr_ + 2) & 0x7FFFE;
      if (slot == 0)
         SetSpriteDatA(index, data);
      else
         SetSpriteDatB(index, data);
      return true;
   }
   default:
      return false;
   }
}

void Denise::SetSpriteCtl(size_t index, unsigned short data)
{
   Sprite& sprite = sprites_[index];
   sprite.attached_ = (data & 0x80) != 0;
   sprite.evpos_ = static_cast<unsigned short>(((data >> 8) & 0xFF) | ((data & 0x2) << 7));
   sprite.svpos_ = static_cast<unsigned short>((sprite.svpos_ & 0xFF) | ((data & 0x4) << 6));
   sprite.shpos_ = static_cast<unsigned short>((sprite.shpos_ & 0x1FE) | (data & 0x1));
   sprite.armed_ = false;
}

void Denise::SetSpritePos(size_t index, unsigned short data)
{
   Sprite& sprite = sprites_[index];
   sprite.shpos_ = static_cast<unsigned short>((sprite.shpos_ & 0x1) | ((data & 0xFF) << 1));
   sprite.svpos_ = static_cast<unsigned short>((sprite.svpos_ & 0x100) | ((data >> 8) & 0xFF));
}

void Denise::SetSpritePth(size_t index, unsigned short data)
{
   sprites_[index].ptr_ = (sprites_[index].ptr_ & 0xFFFF) | ((data & 0x7) << 16);
}

void Denise::SetSpritePtl(size_t index, unsigned short data)
{
   sprites_[index].ptr_ = (sprites_[index].ptr_ & 0x70000) | (data & 0xFFFE);
}

void Denise::SetSpriteDatA(size_t index, unsigned short data)
{
   sprites_[index].datA_ = data;
   sprites_[index].armed_ = true;
}

void Denise::SetSpriteDatB(size_t index, unsigned short data)
{
   sprites_[index].datB_ = data;
}

void Denise::Sprite::Reset()
{
   ptr_ = 0;
   svpos_ = 0;
   shpos_ = 0;
   evpos_ = 0;
   attached_ = false;
   datA_ = datB_ = 0;
   armed_ = false;
   shift_a_ = shift_b_ = 0;
   shift_count_ = 0;
   dma_state_ = DMA_IDLE;
}

/////////////////////////////////////////////////////////////////////////////
// Snapshot
void Denise::SyncState(StateArchive& archive)
{
   archive.Tag(0x44454E30);      // DEN0
   archive.Sync(bplxdat_, nb_bitplanes_, current_line_, pixel_counter_, color_, display_, used_display_, delay_line_, delay_pos_,
      hpos_counter_, lores_h_, ham_color_, in_vertical_window_);
   if (archive.GetVersion() >= 2)
   {
      archive.Sync(shown_color_, nb_color_changes_);
      for (ColorChange& change : color_changes_)
         archive.Sync(change.h, change.index, change.color);
      if (nb_color_changes_ > MAX_COLOR_CHANGES)
      {
         nb_color_changes_ = 0;
         archive.Fail();
      }
   }
   else
   {
      memcpy(shown_color_, color_, sizeof(shown_color_));
      nb_color_changes_ = 0;
   }
   for (Sprite& s : sprites_)
      archive.Sync(s.ptr_, s.svpos_, s.shpos_, s.evpos_, s.attached_, s.datA_, s.datB_, s.armed_, s.shift_a_, s.shift_b_, s.shift_count_, s.dma_state_);
   if (archive.GetVersion() >= 3)
      archive.Sync(clxcon_, clxdat_);
   else
      clxcon_ = clxdat_ = 0;
}
