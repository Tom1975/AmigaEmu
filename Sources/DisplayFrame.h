#pragma once

class DisplayFrame
{
public:
   // Get Frame buffer
   virtual unsigned int * GetFrameBuffer(unsigned int line) = 0;
   virtual  void VSync() = 0;

   // Control the pixel flux
   virtual void HSync() = 0;
   virtual void Add16Pixels(unsigned int*) = 0;

};

// What a PAL monitor shows of the frame. The frame has everything, the sync and blanking times too : it starts at the
// horizontal sync (columns : hires pixels) and at the vertical sync (2 rows per line).
// Horizontally : the 52 us of an active line (738 of the 908 columns), centered on the standard screen of the Amiga, which
// starts at column 192 (DIWSTRT $81). The blanking ($0F to $35) takes the columns 896 to 908, then 0 to 140.
// Vertically : from the end of the vertical blanking (line 26) to its start (line 311).
struct MonitorPicture
{
   static constexpr int LEFT = 143;
   static constexpr int WIDTH = 738;
   static constexpr int TOP = (26 - 2) * 2;
   static constexpr int HEIGHT = (311 - 26) * 2;
   // Size of the picture, once on a 4:3 tube : the pixels are not square
   static constexpr float ASPECT_RATIO = 4.0f / 3.0f;
};
