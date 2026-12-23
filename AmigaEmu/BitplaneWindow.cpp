#include "ToolWindows.h"

#include <cstdlib>
#include <SDL3/SDL.h>

#include "imgui.h"

namespace
{
   const unsigned int CHIP_RAM_SIZE = 512 * 1024;
}

BitplaneWindow::BitplaneWindow(AmigaEmulation* emu_handler, SDL_Renderer* renderer) :
   ToolWindow("Bitplanes", emu_handler), renderer_(renderer), texture_(nullptr),
   pixels_(VIEW_WIDTH * VIEW_HEIGHT, 0xFFFFFF), selected_bitmap_(-1), selected_bitplane_(-1)
{
   address_[0] = '\0';
   if (renderer_ != nullptr)
   {
      texture_ = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STREAMING, VIEW_WIDTH, VIEW_HEIGHT);
      SDL_SetTextureScaleMode(texture_, SDL_SCALEMODE_NEAREST);
   }
}

BitplaneWindow::~BitplaneWindow()
{
   if (texture_ != nullptr)
      SDL_DestroyTexture(texture_);
}

// BitMap structure (graphics.library) : BytesPerRow, Rows, Flags, Depth, pad, Planes[8]
void BitplaneWindow::UpdateBitmapStructure()
{
   current_bitmap_ = BitmapStruct();
   if (selected_bitmap_ < 0 || selected_bitmap_ >= static_cast<int>(bitmaps_.size()))
      return;
   const unsigned int addr = bitmaps_[selected_bitmap_];
   if (addr + 8 + 8 * 4 > CHIP_RAM_SIZE)
      return;

   const unsigned char* ram = emu_handler_->GetMotherboard()->GetBus()->GetRam();
   current_bitmap_.byte_per_row = (ram[addr] << 8) | ram[addr + 1];
   current_bitmap_.rows = (ram[addr + 2] << 8) | ram[addr + 3];
   current_bitmap_.depth = ram[addr + 5];
   for (int i = 0; i < current_bitmap_.depth && i < 8; i++)
   {
      const unsigned char* p = &ram[addr + 8 + i * 4];
      current_bitmap_.bitplanes[i] = (p[0] << 24) | (p[1] << 16) | (p[2] << 8) | p[3];
   }
   if (selected_bitplane_ >= current_bitmap_.depth || selected_bitplane_ >= 8)
      selected_bitplane_ = -1;
}

void BitplaneWindow::UpdateBitplaneOverview()
{
   std::fill(pixels_.begin(), pixels_.end(), 0xFFFFFF);
   if (selected_bitplane_ >= 0)
   {
      const unsigned char* ram = emu_handler_->GetMotherboard()->GetBus()->GetRam();
      unsigned int addr = current_bitmap_.bitplanes[selected_bitplane_];
      for (int y = 0; y < current_bitmap_.rows && y < VIEW_HEIGHT; y++)
      {
         unsigned int* line = &pixels_[y * VIEW_WIDTH];
         for (int x = 0; x < current_bitmap_.byte_per_row; x += 2, addr += 2)
         {
            if (x * 8 + 16 > VIEW_WIDTH || addr + 1 >= CHIP_RAM_SIZE)
               continue;
            const unsigned short word = (ram[addr] << 8) | ram[addr + 1];
            for (int b = 0; b < 16; b++)
               line[x * 8 + b] = ((word >> (15 - b)) & 0x1) ? 0 : 0xFFFFFF;
         }
      }
   }
   if (texture_ != nullptr)
      SDL_UpdateTexture(texture_, nullptr, pixels_.data(), VIEW_WIDTH * sizeof(unsigned int));
}

void BitplaneWindow::Refresh()
{
   UpdateBitmapStructure();
   UpdateBitplaneOverview();
}

void BitplaneWindow::DrawContent()
{
   // Add a BitMap structure, from its address
   ImGui::SetNextItemWidth(120);
   const bool enter = ImGui::InputTextWithHint("##bitmap", "BitMap address", address_, sizeof(address_), ImGuiInputTextFlags_CharsHexadecimal | ImGuiInputTextFlags_EnterReturnsTrue);
   ImGui::SameLine();
   if ((ImGui::Button("Add") || enter) && address_[0] != '\0')
   {
      bitmaps_.push_back(static_cast<unsigned int>(strtoul(address_, nullptr, 16)));
      selected_bitmap_ = static_cast<int>(bitmaps_.size()) - 1;
      selected_bitplane_ = -1;
      Refresh();
   }
   ImGui::SameLine();
   if (ImGui::Button("Refresh"))
      Refresh();

   const float list_width = 160;
   ImGui::BeginGroup();
   ImGui::TextUnformatted("Bitmaps");
   ImGui::BeginChild("bitmaps", ImVec2(list_width, 150), ImGuiChildFlags_Borders);
   for (int i = 0; i < static_cast<int>(bitmaps_.size()); i++)
   {
      char label[32];
      snprintf(label, sizeof(label), "Bitmap #%6X##%d", bitmaps_[i], i);
      if (ImGui::Selectable(label, selected_bitmap_ == i))
      {
         selected_bitmap_ = i;
         selected_bitplane_ = -1;
         Refresh();
      }
   }
   ImGui::EndChild();
   ImGui::TextUnformatted("Bitplanes");
   ImGui::BeginChild("bitplanes", ImVec2(list_width, 0), ImGuiChildFlags_Borders);
   for (int i = 0; i < current_bitmap_.depth && i < 8; i++)
   {
      char label[32];
      snprintf(label, sizeof(label), "Bitplane #%d", i);
      if (ImGui::Selectable(label, selected_bitplane_ == i))
      {
         selected_bitplane_ = i;
         UpdateBitplaneOverview();
      }
   }
   ImGui::EndChild();
   ImGui::EndGroup();

   ImGui::SameLine();
   ImGui::BeginGroup();
   if (selected_bitmap_ >= 0)
      ImGui::Text("%u bytes per row, %u rows, depth %u", current_bitmap_.byte_per_row, current_bitmap_.rows, current_bitmap_.depth);
   else
      ImGui::TextUnformatted("No bitmap selected");
   if (texture_ != nullptr)
      ImGui::Image(ImTextureRef((ImTextureID)(intptr_t)texture_), ImVec2(VIEW_WIDTH, VIEW_HEIGHT));
   ImGui::EndGroup();
}
