#include "ToolWindows.h"

#include <cstdarg>
#include <cstdio>

#include "imgui.h"
#include "FunctionHelper.h"

namespace
{
   const unsigned int CHIP_RAM_SIZE = 512 * 1024;

   std::string Format(const char* format, ...)
   {
      char buffer[256];
      va_list args;
      va_start(args, format);
      vsnprintf(buffer, sizeof(buffer), format, args);
      va_end(args);
      return buffer;
   }

   // Reads in chip RAM or in the Kickstart ROM, without side effect on the emulation
   class MemoryReader
   {
   public:
      explicit MemoryReader(Motherboard* motherboard) :
         ram_(motherboard->GetBus()->GetRam()), rom_(motherboard->GetRom())
      {
      }

      unsigned char Byte(unsigned int address) const
      {
         address &= 0xFFFFFF;
         if (address < CHIP_RAM_SIZE)
            return ram_[address];
         if (address >= 0xFC0000)
            return rom_[address & 0x3FFFF];
         return 0;
      }
      unsigned int Word(unsigned int address) const { return (Byte(address) << 8) | Byte(address + 1); }
      unsigned int Long(unsigned int address) const { return (Word(address) << 16) | Word(address + 2); }
      std::string String(unsigned int address) const
      {
         std::string str;
         for (unsigned int i = 0; i < 64; i++)
         {
            const char c = static_cast<char>(Byte(address + i));
            if (c == '\0')
               break;
            str += c;
         }
         return str;
      }

   private:
      const unsigned char* ram_;
      const unsigned char* rom_;
   };

   // Offsets in the exec structures
   const unsigned int LN_NAME = 10;
   const unsigned int TC_SIGWAIT = 22;
   const unsigned int TC_SIGRECVD = 26;
   const unsigned int TC_SPREG = 54;
}

ExecWindow::ExecWindow(AmigaEmulation* emu_handler) :
   ToolWindow("Exec", emu_handler), debug_interface_(nullptr), debug_window_(nullptr)
{
}

void ExecWindow::SetDebugInterface(DebugInterface* debug_interface, ToolWindow* debug_window)
{
   debug_interface_ = debug_interface;
   debug_window_ = debug_window;
}

// Task structure : name, stack and signals
static void AddTaskDetails(const MemoryReader& mem, unsigned int task, ExecWindow::Node& item)
{
   item.children.push_back({ Format("Base address : %6X", task) });
   item.children.push_back({ Format("Stack sp : %6X", mem.Long(task + TC_SPREG)) });
   item.children.push_back({ Format("SIGNAL_WAIT : %8.8X", mem.Long(task + TC_SIGWAIT)) });
   item.children.push_back({ Format("SIGNAL_RECV : %8.8X", mem.Long(task + TC_SIGRECVD)) });
}

void ExecWindow::AddTask(unsigned int task_address_ptr, Node& root)
{
   MemoryReader mem(emu_handler_->GetMotherboard());
   const unsigned int task = mem.Long(task_address_ptr);
   if (task == 0 || task >= CHIP_RAM_SIZE)
      return;
   const std::string name = mem.String(mem.Long(task + LN_NAME));
   if (name.empty())
      return;
   Node item{ name };
   AddTaskDetails(mem, task, item);
   root.children.push_back(item);
}

// Exec list : from the head to the tail node (the one without successor)
void ExecWindow::UpdateList(unsigned int list_address, Node& root, bool task)
{
   MemoryReader mem(emu_handler_->GetMotherboard());
   unsigned int node = mem.Long(list_address);
   for (int count = 0; count < 256 && node != 0 && node < CHIP_RAM_SIZE; count++)
   {
      const unsigned int next = mem.Long(node);
      if (next == 0)
         break;
      const std::string name = mem.String(mem.Long(node + LN_NAME));
      if (!name.empty())
      {
         Node item{ name };
         if (task)
            AddTaskDetails(mem, node, item);
         else
            item.children.push_back({ Format("Base address : %6X", node) });
         root.children.push_back(item);
      }
      node = next;
   }
}

void ExecWindow::AddLibraries(Node& root)
{
   MemoryReader mem(emu_handler_->GetMotherboard());
   const unsigned int exec_base = mem.Long(4);
   unsigned int node = mem.Long(exec_base + 0x17A);
   for (int count = 0; count < 256 && node != 0 && node < CHIP_RAM_SIZE; count++)
   {
      const unsigned int next = mem.Long(node);
      if (next == 0)
         break;
      const std::string lib_name = mem.String(mem.Long(node + LN_NAME));
      Node item{ lib_name };
      Node base{ Format("Base address : %6X", node) };

      // Jump table : JMP abs.l, or NOP + BRA for the libraries in RAM
      unsigned int vector_address = node - 6;
      const unsigned int jmp = mem.Word(vector_address);
      for (int f = 0; f < 512 && vector_address > 6; f++, vector_address -= 6)
      {
         unsigned int func_addr;
         if (jmp == 0x4EF9 && mem.Word(vector_address) == 0x4EF9)
            func_addr = mem.Long(vector_address + 2);
         else if (jmp == 0x4E71 && (mem.Word(vector_address + 2) & 0xFF00) == 0x6000)
            func_addr = vector_address + 4 + static_cast<short>(mem.Word(vector_address + 4));
         else
            break;

         const short index = static_cast<short>(vector_address - node);
         const std::string func_name = FunctionHelper::GetFunctionName(lib_name, index);
         Node func;
         if (!func_name.empty())
            func.label = Format("-$%4X (%s) : %6X", node - vector_address, func_name.c_str(), func_addr);
         else
            func.label = Format("-$%4X : %6X", node - vector_address, func_addr);
         func.address = static_cast<int>(func_addr);
         base.children.push_back(func);
      }
      item.children.push_back(base);
      root.children.push_back(item);
      node = next;
   }
}

void ExecWindow::Refresh()
{
   MemoryReader mem(emu_handler_->GetMotherboard());
   const unsigned int exec_base = mem.Long(4);

   root_ = Node{ Format("ExecBase : %6X", exec_base) };
   if (exec_base >= CHIP_RAM_SIZE)
      return;

   Node memory{ "MEMORY LIST" };
   UpdateList(exec_base + 0x142, memory, false);
   root_.children.push_back(memory);

   Node resources{ "RESOURCE" };
   UpdateList(exec_base + 0x150, resources, false);
   root_.children.push_back(resources);

   Node devices{ "DEVICES" };
   UpdateList(exec_base + 0x15E, devices, false);
   root_.children.push_back(devices);

   Node current{ "CURRENT_TASK" };
   AddTask(exec_base + 0x114, current);
   root_.children.push_back(current);

   Node ready{ "TASK_READY" };
   UpdateList(exec_base + 0x196, ready, true);
   root_.children.push_back(ready);

   Node wait{ "TASK_WAIT" };
   UpdateList(exec_base + 0x1A4, wait, true);
   root_.children.push_back(wait);

   Node libraries{ "LIBRARIES" };
   AddLibraries(libraries);
   root_.children.push_back(libraries);

   Node vectors{ "Interrupt Vectors" };
   for (unsigned int i = 1; i < 8; i++)
   {
      const unsigned int vector = mem.Long((24 + i) * 4);
      Node item{ Format("Int %u", i) };
      item.children.push_back({ Format("Base address : %6X", vector), static_cast<int>(vector) });
      vectors.children.push_back(item);
   }
   root_.children.push_back(vectors);
}

void ExecWindow::DrawNode(const Node& node, int id)
{
   ImGui::PushID(id);
   ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_OpenOnDoubleClick | ImGuiTreeNodeFlags_SpanAvailWidth;
   if (node.children.empty())
      flags |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;
   const bool open = ImGui::TreeNodeEx("##node", flags, "%s", node.label.c_str());
   if (node.address >= 0 && ImGui::IsItemHovered())
   {
      ImGui::SetTooltip("Double click : disassemble at %6X", node.address);
      if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && debug_interface_ != nullptr)
      {
         debug_interface_->SetAddress(static_cast<unsigned int>(node.address));
         if (debug_window_ != nullptr && !debug_window_->IsOpen())
            debug_window_->Show();
      }
   }
   if (open && !node.children.empty())
   {
      for (int i = 0; i < static_cast<int>(node.children.size()); i++)
         DrawNode(node.children[i], i);
      ImGui::TreePop();
   }
   ImGui::PopID();
}

void ExecWindow::DrawContent()
{
   if (ImGui::Button("Refresh"))
      Refresh();
   ImGui::BeginChild("exec", ImVec2(0, 0), ImGuiChildFlags_Borders);
   DrawNode(root_, 0);
   ImGui::EndChild();
}
