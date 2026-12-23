#pragma once

#include <atomic>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

#include "DisplayFrame.h"

// Frame buffer written by the emulation thread, shown by the UI thread.
// The emulation writes into a back buffer ; each VSync copies it to the front buffer.
class Display : public DisplayFrame
{
public:
   static const unsigned int WIDTH = 1024;
   static const unsigned int HEIGHT = 1024;

   Display();
   virtual ~Display();

   // DisplayFrame (emulation thread)
   virtual unsigned int* GetFrameBuffer(unsigned int line);
   virtual void HSync();
   virtual void VSync();
   virtual void Add16Pixels(unsigned int*);

   // UI thread : copy the last complete frame if a new one is available. Returns false if none
   bool GetNewFrame(std::vector<unsigned int>& pixels);

   // Frame counting (for unattended runs)
   unsigned int GetFrameCount() const { return frame_count_; }
   // When the given frame is complete, it is kept and IsFrameLimitReached() becomes true. 0 : disabled
   void SetFrameLimit(unsigned int frame_limit) { frame_limit_ = frame_limit; }
   bool IsFrameLimitReached() const { return frame_limit_reached_; }
   // Save the frame kept at the frame limit (png)
   bool SaveLastFrame(const std::string& path);

   // Called by the emulation thread at each VSync, with the number of the frame just completed.
   // Set it before the emulation starts
   void SetVSyncCallback(std::function<void(unsigned int)> callback) { vsync_callback_ = std::move(callback); }
   // Save the frame just completed (png). Only from the VSync callback
   bool SaveCurrentFrame(const std::string& path);

private:
   void Init();

   std::vector<unsigned int> back_buffer_;

   std::mutex front_mutex_;
   std::vector<unsigned int> front_buffer_;
   bool new_frame_;

   // Pixel/line handling
   unsigned int index_current_line_;
   unsigned int* current_line_;
   unsigned int* next_line_;
   unsigned int pixel_current_index_;

   std::atomic<unsigned int> frame_count_{ 0 };
   std::atomic<unsigned int> frame_limit_{ 0 };
   std::atomic<bool> frame_limit_reached_{ false };
   std::vector<unsigned int> last_frame_;
   std::function<void(unsigned int)> vsync_callback_;

   static bool SavePng(const std::vector<unsigned int>& pixels, const std::string& path);
};
