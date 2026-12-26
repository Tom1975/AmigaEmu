#pragma once

// Test bench for the display : a motherboard whose screen is captured like the frontend does it,
// registers written directly, and helpers to build playfields and sprites in chip RAM.

#include <cstring>
#include <vector>

#include "TestEngineCpu.h"

namespace display_test
{
   const unsigned int PLANES = 0x20000;
   const unsigned int SPRITE = 0x30000;

   // Screen kept like the frontend does : one line written per HSync, doubled
   class CaptureFrame : public DisplayFrame
   {
   public:
      static const unsigned int WIDTH = 1024;
      CaptureFrame() : buffer_(WIDTH * 1024, 0) { Restart(); }

      virtual unsigned int* GetFrameBuffer(unsigned int line) { return &buffer_[(line % 1024) * WIDTH]; }
      virtual void VSync() { Restart(); }
      virtual void HSync()
      {
         pixel_ = 0;
         memcpy(next_, current_, WIDTH * sizeof(unsigned int));
         current_ = GetFrameBuffer(line_++);
         next_ = GetFrameBuffer(line_++);
      }
      virtual void Add16Pixels(unsigned int* pixels)
      {
         if (pixel_ + 16 > WIDTH) return;
         memcpy(&current_[pixel_], pixels, 16 * sizeof(unsigned int));
         pixel_ += 16;
      }
      // Pixels of a frame line (2 per vertical position)
      const unsigned int* Line(unsigned int line) { return GetFrameBuffer(line); }
      // First column of this color, -1 if none
      int FirstColumn(unsigned int line, unsigned int rgb)
      {
         for (unsigned int x = 0; x < WIDTH; x++)
            if (Line(line)[x] == rgb) return static_cast<int>(x);
         return -1;
      }
      int Count(unsigned int line, unsigned int rgb)
      {
         int n = 0;
         for (unsigned int x = 0; x < WIDTH; x++)
            if (Line(line)[x] == rgb) n++;
         return n;
      }

   private:
      void Restart()
      {
         line_ = 0;
         current_ = GetFrameBuffer(line_++);
         next_ = GetFrameBuffer(line_++);
         pixel_ = 0;
      }
      std::vector<unsigned int> buffer_;
      unsigned int line_;
      unsigned int* current_;
      unsigned int* next_;
      unsigned int pixel_;
   };

   // Capture row of a vertical position : the frame restarts at the VSync (line 2), 2 rows per line
   inline unsigned int Row(unsigned int vpos) { return (vpos - 2) * 2; }

   const unsigned int BLACK = 0x000000;
   const unsigned int WHITE = 0xFFFFFF;
   const unsigned int RED = 0xFF0000;
   const unsigned int GREEN = 0x00FF00;
   const unsigned int BLUE = 0x0000FF;

   class DisplayRig
   {
   public:
      DisplayRig()
      {
         memset(engine_.GetRam(), 0, 512 * 1024);
         const unsigned char loop[] = { 0x60, 0xFE };     // BRA.S * : keep the CPU quiet
         engine_.RunOpcode(loop, sizeof(loop), 1);
         engine_.GetMotherboard()->SetDisplayFrame(&frame_);
      }

      void Reg(unsigned int address, unsigned short data) { engine_.GetBus()->SetRGA(address, data); }
      void Word(unsigned int address, unsigned short data)
      {
         engine_.GetRam()[address] = data >> 8;
         engine_.GetRam()[address + 1] = data & 0xFF;
      }

      void GoTo(unsigned int line, unsigned int hpos = 40)
      {
         Agnus* agnus = engine_.GetMotherboard()->GetAgnus();
         do { engine_.GetMotherboard()->Tick(); } while (agnus->GetVerticalPos() != line || agnus->GetHorizontalPos() != hpos);
      }

      // Lowres screen, 1 plane : the first pixel of each line is set (color 1 = white)
      void Screen()
      {
         GoTo(10);
         for (int line = 0; line < 256; line++)
            Word(PLANES + line * 40, 0x8000);
         Reg(0x8E, 0x2C81);
         Reg(0x90, 0x2CC1);
         Reg(0x92, 0x38);
         Reg(0x94, 0xD0);
         Reg(0x100, 0x1200);
         Reg(0x102, 0);
         Reg(0x104, 0x24);        // Sprites in front of the playfields
         Reg(0x108, 0);
         Reg(0xE0, PLANES >> 16);
         Reg(0xE2, PLANES & 0xFFFF);
         Reg(0x180, 0x000);
         Reg(0x182, 0xFFF);
         Reg(0x1A2, 0xF00);       // Sprite 0-1 : colors 17, 18, 19
         Reg(0x1A4, 0x0F0);
         Reg(0x1A6, 0x00F);
      }

      // One plane, every word = fill, from line 0x2C. DIW and DDF given
      void Playfield(unsigned short bplcon0, unsigned short ddfstrt, unsigned short ddfstop,
         unsigned short diwstrt, unsigned short diwstop, unsigned short fill = 0xFFFF)
      {
         GoTo(10);
         for (unsigned int i = 0; i < 0x10000; i += 2)
            Word(PLANES + i, fill);
         Reg(0x8E, diwstrt);
         Reg(0x90, diwstop);
         Reg(0x92, ddfstrt);
         Reg(0x94, ddfstop);
         Reg(0x100, bplcon0);
         Reg(0x102, 0);
         Reg(0x104, 0x24);
         Reg(0x108, 0);
         Reg(0x10A, 0);
         Reg(0xE0, PLANES >> 16);
         Reg(0xE2, PLANES & 0xFFFF);
         Reg(0x180, 0x000);
         Reg(0x182, 0xFFF);
         Reg(0x96, 0x8300);
      }

      // Sprite structure in memory : POS, CTL, data lines, then 0, 0
      void Sprite(unsigned int address, unsigned short hstart, unsigned short vstart, unsigned short vstop,
         const std::vector<std::pair<unsigned short, unsigned short>>& lines, bool attached = false)
      {
         const unsigned short pos = static_cast<unsigned short>(((vstart & 0xFF) << 8) | ((hstart >> 1) & 0xFF));
         const unsigned short ctl = static_cast<unsigned short>(((vstop & 0xFF) << 8) | (attached ? 0x80 : 0) |
            ((vstart & 0x100) ? 4 : 0) | ((vstop & 0x100) ? 2 : 0) | (hstart & 1));
         Word(address, pos);
         Word(address + 2, ctl);
         for (size_t i = 0; i < lines.size(); i++)
         {
            Word(address + 4 + i * 4, lines[i].first);
            Word(address + 6 + i * 4, lines[i].second);
         }
         Word(address + 4 + lines.size() * 4, 0);
         Word(address + 6 + lines.size() * 4, 0);
      }

      // Pointer written again before each frame, like a copper list does
      void SpritePointer(int sprite, unsigned int address)
      {
         pointers_[sprite] = address;
         Reg(0x120 + sprite * 4, address >> 16);
         Reg(0x122 + sprite * 4, address & 0xFFFF);
      }

      // Run one full frame (the control words are read at line 25)
      void Frame()
      {
         GoTo(20);
         for (int i = 0; i < 8; i++)
         {
            if (pointers_[i] != 0)
               SpritePointer(i, pointers_[i]);
         }
         GoTo(300);
      }

      CaptureFrame& Capture() { return frame_; }
      TestEngineCpu& Engine() { return engine_; }

   private:
      TestEngineCpu engine_;
      CaptureFrame frame_;
      unsigned int pointers_[8] = {};
   };
}

