#include "Display.h"

#include <cstring>
#include <SDL3/SDL.h>

Display::Display() :
   back_buffer_(WIDTH * HEIGHT, 0), front_buffer_(WIDTH * HEIGHT, 0), new_frame_(false)
{
   Init();
}

Display::~Display()
{
}

void Display::Init()
{
   index_current_line_ = 0;
   current_line_ = GetFrameBuffer(index_current_line_++);
   next_line_ = GetFrameBuffer(index_current_line_++);
   pixel_current_index_ = 0;
}

unsigned int* Display::GetFrameBuffer(unsigned int line)
{
   return &back_buffer_[(line % HEIGHT) * WIDTH];
}

void Display::VSync()
{
   {
      std::lock_guard<std::mutex> lock(front_mutex_);
      front_buffer_ = back_buffer_;
      new_frame_ = true;
   }

   const unsigned int frame = ++frame_count_;
   if (frame_limit_ != 0 && frame == frame_limit_)
   {
      // Called from the emulation thread : the frame is complete here
      last_frame_ = back_buffer_;
      frame_limit_reached_ = true;
   }
   if (vsync_callback_)
      vsync_callback_(frame);

   Init();
}

void Display::HSync()
{
   pixel_current_index_ = 0;
   memcpy(next_line_, current_line_, WIDTH * sizeof(unsigned int));
   current_line_ = GetFrameBuffer(index_current_line_++);
   next_line_ = GetFrameBuffer(index_current_line_++);
}

void Display::Add16Pixels(unsigned int* pixels)
{
   if (pixel_current_index_ + 16 > WIDTH)
      return;
   memcpy(&current_line_[pixel_current_index_], pixels, 16 * sizeof(unsigned int));
   pixel_current_index_ += 16;
}

bool Display::GetNewFrame(std::vector<unsigned int>& pixels)
{
   std::lock_guard<std::mutex> lock(front_mutex_);
   if (!new_frame_)
      return false;
   pixels = front_buffer_;
   new_frame_ = false;
   return true;
}

bool Display::SaveLastFrame(const std::string& path)
{
   if (!frame_limit_reached_)
      return false;
   return SavePng(last_frame_, path);
}

bool Display::SaveCurrentFrame(const std::string& path)
{
   return SavePng(back_buffer_, path);
}

// The same picture as in the window, in Amiga pixels
bool Display::SavePng(const std::vector<unsigned int>& pixels, const std::string& path)
{
   SDL_Surface* surface = SDL_CreateSurfaceFrom(MonitorPicture::WIDTH, MonitorPicture::HEIGHT, SDL_PIXELFORMAT_XRGB8888,
      const_cast<unsigned int*>(&pixels[MonitorPicture::TOP * WIDTH + MonitorPicture::LEFT]), WIDTH * sizeof(unsigned int));
   if (surface == nullptr)
      return false;
   const bool ok = SDL_SavePNG(surface, path.c_str());
   SDL_DestroySurface(surface);
   return ok;
}
