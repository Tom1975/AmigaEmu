#pragma once

// Debug windows (Dear ImGui)

#include <atomic>
#include <string>
#include <vector>

#include "AmigaEmulation.h"
#include "DebugInterface.h"
#include "Disassembler68k.h"

struct SDL_Renderer;
struct SDL_Texture;

// Base of the debug windows : the content is computed again when the emulation stops
// (Update(), from the emulation thread), when the window is shown, or on user actions.
class ToolWindow : public IUpdate
{
public:
   ToolWindow(const char* title, AmigaEmulation* emu_handler);
   virtual ~ToolWindow() {}

   void Show();
   bool IsOpen() const { return open_; }

   // IUpdate : called by the emulation thread
   virtual void Update() { dirty_ = true; }

   // UI thread, each frame
   void Draw();

protected:
   virtual void Refresh() = 0;
   virtual void DrawContent() = 0;
   virtual float DefaultWidth() { return 500; }
   virtual float DefaultHeight() { return 500; }

   std::string title_;
   int index_;   // Creation order : position of the window the first time
   AmigaEmulation* emu_handler_;
   bool open_;
   std::atomic<bool> dirty_;
};

// CPU : registers, disassembly, stack, breakpoints
class CpuWindow : public ToolWindow, public DebugInterface
{
public:
   explicit CpuWindow(AmigaEmulation* emu_handler);

   // DebugInterface
   virtual void SetAddress(unsigned int addr);

protected:
   virtual void Refresh();
   virtual void DrawContent();
   virtual float DefaultWidth() { return 820; }
   virtual float DefaultHeight() { return 600; }

private:
   void DrawCpu();
   void UpdateDisassembly(unsigned int offset);

   struct Line
   {
      unsigned int address;
      std::string text;
   };

   Disassembler68k disassembler_;
   std::vector<std::pair<std::string, unsigned int>> registers_;
   std::vector<Line> disassembly_;
   std::vector<Line> stack_;
   std::vector<std::string> breakpoints_;
   unsigned int disassembly_address_;
   int pending_address_;   // Address asked with SetAddress before the next Refresh, -1 : none
   unsigned int pc_;
   int selected_line_;
   int selected_breakpoint_;
   char dasm_address_[16];
   char bp_text_[64];
};

// Memory : hexadecimal dump, pattern search
class MemoryWindow : public ToolWindow
{
public:
   explicit MemoryWindow(AmigaEmulation* emu_handler);

protected:
   virtual void Refresh();
   virtual void DrawContent();
   virtual float DefaultWidth() { return 640; }

private:
   void Search();

   unsigned int start_addr_;
   std::vector<std::string> lines_;
   char address_[16];
   char pattern_[128];
   std::string search_status_;
};

// Copper : registers and the two copper lists
class CopperWindow : public ToolWindow
{
public:
   explicit CopperWindow(AmigaEmulation* emu_handler);

protected:
   virtual void Refresh();
   virtual void DrawContent();
   virtual float DefaultWidth() { return 820; }

private:
   static std::string Decode(unsigned short instr1, unsigned short instr2);
   void DecodeList(unsigned int address, std::vector<std::string>& list);

   std::vector<std::pair<const char*, unsigned int>> registers_;
   std::vector<std::string> copperlist_1_;
   std::vector<std::string> copperlist_2_;
};

// Exec : structures of the operating system (lists, tasks, libraries, vectors)
class ExecWindow : public ToolWindow
{
public:
   explicit ExecWindow(AmigaEmulation* emu_handler);
   // Double click on an address : show it in the disassembly
   void SetDebugInterface(DebugInterface* debug_interface, ToolWindow* debug_window);

   struct Node
   {
      std::string label;
      int address = -1;    // Address to disassemble on double click, -1 : none
      std::vector<Node> children;
   };

protected:
   virtual void Refresh();
   virtual void DrawContent();

private:
   void DrawNode(const Node& node, int id);
   void AddTask(unsigned int task_address_ptr, Node& root);
   void UpdateList(unsigned int list_address, Node& root, bool task);
   void AddLibraries(Node& root);

   Node root_;
   DebugInterface* debug_interface_;
   ToolWindow* debug_window_;
};

// Bitplanes : shows the bitplanes of a BitMap structure
class BitplaneWindow : public ToolWindow
{
public:
   BitplaneWindow(AmigaEmulation* emu_handler, SDL_Renderer* renderer);
   virtual ~BitplaneWindow();

protected:
   virtual void Refresh();
   virtual void DrawContent();
   virtual float DefaultWidth() { return 900; }
   virtual float DefaultHeight() { return 520; }

private:
   static const int VIEW_WIDTH = 800;
   static const int VIEW_HEIGHT = 300;

   void UpdateBitmapStructure();
   void UpdateBitplaneOverview();

   struct BitmapStruct
   {
      unsigned short byte_per_row = 0;
      unsigned short rows = 0;
      unsigned char depth = 0;
      unsigned int bitplanes[8] = {};
   };

   SDL_Renderer* renderer_;
   SDL_Texture* texture_;
   std::vector<unsigned int> pixels_;
   std::vector<unsigned int> bitmaps_;
   int selected_bitmap_;
   int selected_bitplane_;
   BitmapStruct current_bitmap_;
   char address_[16];
};

// Disk drives : track, side, head position
class DiskWindow : public ToolWindow
{
public:
   explicit DiskWindow(AmigaEmulation* emu_handler);

protected:
   virtual void Refresh();
   virtual void DrawContent();
   virtual float DefaultWidth() { return 360; }
   virtual float DefaultHeight() { return 160; }

private:
   struct DriveState
   {
      int track = 0;
      int side = 0;
      size_t head = 0;
      bool motor = false;
   };
   DriveState drives_[4];
};
