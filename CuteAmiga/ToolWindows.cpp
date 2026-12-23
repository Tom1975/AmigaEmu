#include "ToolWindows.h"

#include <cctype>
#include <cstdarg>
#include <cstdio>
#include <cstring>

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

   // Hexadecimal value typed by the user. Returns false if empty or invalid
   bool ParseHex(const char* text, unsigned int& value)
   {
      while (*text == ' ' || *text == '$') text++;
      if (text[0] == '0' && (text[1] == 'x' || text[1] == 'X')) text += 2;
      if (*text == '\0')
         return false;
      char* end = nullptr;
      const unsigned long result = strtoul(text, &end, 16);
      while (*end == ' ') end++;
      if (*end != '\0')
         return false;
      value = static_cast<unsigned int>(result);
      return true;
   }
}

/////////////////////////////////////////////////////////////////////////////
// ToolWindow
/////////////////////////////////////////////////////////////////////////////
ToolWindow::ToolWindow(const char* title, AmigaEmulation* emu_handler) :
   title_(title), emu_handler_(emu_handler), open_(false), dirty_(false)
{
   static int count = 0;
   index_ = count++;
   emu_handler_->AddUpdateListener(this);
}

void ToolWindow::Show()
{
   open_ = true;
   dirty_ = true;
   ImGui::SetWindowFocus(title_.c_str());
}

void ToolWindow::Draw()
{
   if (!open_)
      return;
   if (dirty_.exchange(false))
      Refresh();

   const ImVec2 origin = ImGui::GetMainViewport()->WorkPos;
   ImGui::SetNextWindowPos(ImVec2(origin.x + 30.0f + 30.0f * index_, origin.y + 30.0f + 30.0f * index_), ImGuiCond_FirstUseEver);
   ImGui::SetNextWindowSize(ImVec2(DefaultWidth(), DefaultHeight()), ImGuiCond_FirstUseEver);
   if (ImGui::Begin(title_.c_str(), &open_))
      DrawContent();
   ImGui::End();
}

void CpuWindow::DrawContent()
{
   pending_address_ = -1;
   DrawCpu();
}

/////////////////////////////////////////////////////////////////////////////
// CPU
/////////////////////////////////////////////////////////////////////////////
CpuWindow::CpuWindow(AmigaEmulation* emu_handler) :
   ToolWindow("CPU", emu_handler), disassembly_address_(0), pending_address_(-1), pc_(0), selected_line_(-1), selected_breakpoint_(-1)
{
   dasm_address_[0] = '\0';
   bp_text_[0] = '\0';
}

void CpuWindow::SetAddress(unsigned int addr)
{
   UpdateDisassembly(addr);
   // Kept if the window is refreshed before being drawn (opened by this call)
   pending_address_ = static_cast<int>(addr);
}

void CpuWindow::Refresh()
{
   M68k* m68k = emu_handler_->GetCpu();

   // Registers. A7 is the stack pointer : USP or SSP, depending on the mode
   const unsigned int stack_pointer = (m68k->GetDataSr() & 0x2000) ? m68k->GetDataSsp() : m68k->GetDataUsp();
   registers_.clear();
   registers_.push_back({ "PC", m68k->GetPc() });
   for (int i = 0; i < 8; i++)
      registers_.push_back({ Format("D%d", i), m68k->GetDataRegister(i) });
   for (int i = 0; i < 8; i++)
      registers_.push_back({ Format("A%d", i), i == 7 ? stack_pointer : m68k->GetAddressRegister(i) });
   registers_.push_back({ "SSP", m68k->GetDataSsp() });
   registers_.push_back({ "USP", m68k->GetDataUsp() });
   registers_.push_back({ "SR", m68k->GetDataSr() });

   // Stack
   const unsigned char* mem = emu_handler_->GetMotherboard()->GetBus()->GetRam();
   stack_.clear();
   unsigned int offset = stack_pointer;
   for (int i = 0; i < 16 && offset + 3 < CHIP_RAM_SIZE; i++, offset += 4)
   {
      const unsigned int value = (mem[offset] << 24) | (mem[offset + 1] << 16) | (mem[offset + 2] << 8) | mem[offset + 3];
      stack_.push_back({ value, Format("%8.8X  %8.8X", offset, value) });
   }

   // Disassembly from the current instruction (pc - 4 because of the prefetch)
   pc_ = m68k->GetPc() - 4;
   UpdateDisassembly(pending_address_ >= 0 ? static_cast<unsigned int>(pending_address_) : pc_);
   pending_address_ = -1;

   // Breakpoints
   BreakPointHandler* bp_handler = emu_handler_->GetBreakpointHandler();
   breakpoints_.clear();
   for (int i = 0; i < bp_handler->GetBreakpointNumber(); i++)
      breakpoints_.push_back(bp_handler->GetBreakpoint(i)->GetLabel());
   if (selected_breakpoint_ >= static_cast<int>(breakpoints_.size()))
      selected_breakpoint_ = -1;
}

void CpuWindow::UpdateDisassembly(unsigned int offset)
{
   const int ASM_SIZE = 26;
   const int ADD_SIZE = 10;

   Motherboard* motherboard = emu_handler_->GetMotherboard();
   disassembly_address_ = offset;
   disassembly_.clear();
   selected_line_ = -1;
   for (int i = 0; i < 32; i++)
   {
      const unsigned int start = offset;
      std::string str_asm;
      offset = disassembler_.Disassemble(motherboard, offset, str_asm);
      std::string text = Format("%8.8X: ", start) + str_asm;
      if (static_cast<int>(text.size()) < ADD_SIZE + ASM_SIZE)
         text.append(ADD_SIZE + ASM_SIZE - text.size(), ' ');
      for (unsigned int j = start; j < offset; j++)
         text += Format("%2.2X ", motherboard->Read8(j));
      disassembly_.push_back({ start, text });
   }
}

void CpuWindow::DrawCpu()
{
   BreakPointHandler* bp_handler = emu_handler_->GetBreakpointHandler();

   // Execution control
   if (ImGui::Button("Break")) emu_handler_->Break();
   ImGui::SameLine();
   if (ImGui::Button("Step in")) emu_handler_->Step();
   ImGui::SameLine();
   if (ImGui::Button("Run")) emu_handler_->Run();
   ImGui::SameLine(0, 30);
   ImGui::SetNextItemWidth(100);
   const bool enter = ImGui::InputTextWithHint("##dasm_address", "Address", dasm_address_, sizeof(dasm_address_), ImGuiInputTextFlags_CharsHexadecimal | ImGuiInputTextFlags_EnterReturnsTrue);
   ImGui::SameLine();
   if (ImGui::Button("Set top address") || enter)
   {
      unsigned int addr;
      if (ParseHex(dasm_address_, addr) && addr < 0xFFFFFF)
         UpdateDisassembly(addr);
   }

   const float right_width = 260;
   const ImGuiStyle& style = ImGui::GetStyle();

   // Disassembly
   ImGui::BeginChild("disassembly", ImVec2(-right_width - style.ItemSpacing.x, 0), ImGuiChildFlags_Borders);
   for (int i = 0; i < static_cast<int>(disassembly_.size()); i++)
   {
      const Line& line = disassembly_[i];
      bool has_bp = false;
      for (int b = 0; b < bp_handler->GetBreakpointNumber() && !has_bp; b++)
         has_bp = bp_handler->GetBreakpoint(b)->IsThereBreakOnAdress(line.address);

      ImGui::PushID(i);
      if (line.address == pc_)
         ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.85f, 0.3f, 1.0f));
      const std::string text = std::string(has_bp ? "* " : "  ") + line.text;
      if (ImGui::Selectable(text.c_str(), selected_line_ == i))
         selected_line_ = i;
      if (line.address == pc_)
         ImGui::PopStyleColor();
      if (ImGui::BeginPopupContextItem())
      {
         selected_line_ = i;
         if (ImGui::MenuItem("Insert breakpoint", nullptr, false, !has_bp))
         {
            emu_handler_->AddBreakpoint(line.address);
            dirty_ = true;
         }
         if (ImGui::MenuItem("Erase", nullptr, false, has_bp))
         {
            emu_handler_->RemoveBreakpoint(line.address);
            dirty_ = true;
         }
         ImGui::EndPopup();
      }
      ImGui::PopID();
   }
   ImGui::EndChild();

   ImGui::SameLine();
   ImGui::BeginGroup();

   // Registers
   if (ImGui::BeginTable("registers", 2, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY, ImVec2(right_width, 220)))
   {
      ImGui::TableSetupColumn("Register");
      ImGui::TableSetupColumn("Value");
      ImGui::TableSetupScrollFreeze(0, 1);
      ImGui::TableHeadersRow();
      for (auto& reg : registers_)
      {
         ImGui::TableNextRow();
         ImGui::TableNextColumn();
         ImGui::TextUnformatted(reg.first.c_str());
         ImGui::TableNextColumn();
         ImGui::Text("%8.8X", reg.second);
      }
      ImGui::EndTable();
   }

   // Stack : double click to disassemble at this value
   ImGui::TextUnformatted("Stack");
   ImGui::BeginChild("stack", ImVec2(right_width, 140), ImGuiChildFlags_Borders);
   for (int i = 0; i < static_cast<int>(stack_.size()); i++)
   {
      ImGui::PushID(i);
      ImGui::Selectable(stack_[i].text.c_str(), false, ImGuiSelectableFlags_AllowDoubleClick);
      if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
         SetAddress(stack_[i].address);
      ImGui::PopID();
   }
   ImGui::EndChild();

   // Breakpoints
   ImGui::TextUnformatted("Breakpoints");
   ImGui::BeginChild("breakpoints", ImVec2(right_width, 90), ImGuiChildFlags_Borders);
   for (int i = 0; i < static_cast<int>(breakpoints_.size()); i++)
   {
      ImGui::PushID(i);
      if (ImGui::Selectable(breakpoints_[i].c_str(), selected_breakpoint_ == i))
         selected_breakpoint_ = i;
      ImGui::PopID();
   }
   ImGui::EndChild();
   ImGui::SetNextItemWidth(right_width);
   const bool add = ImGui::InputTextWithHint("##bp", "Breakpoint (address)", bp_text_, sizeof(bp_text_), ImGuiInputTextFlags_EnterReturnsTrue);
   if (ImGui::Button("Add") || add)
   {
      if (bp_text_[0] != '\0')
      {
         bp_handler->CreateBreakpoint(bp_text_);
         dirty_ = true;
      }
   }
   ImGui::SameLine();
   if (ImGui::Button("Remove") && selected_breakpoint_ >= 0 && selected_breakpoint_ < bp_handler->GetBreakpointNumber())
   {
      emu_handler_->RemoveBreakpoint(bp_handler->GetBreakpoint(selected_breakpoint_));
      selected_breakpoint_ = -1;
      dirty_ = true;
   }
   ImGui::SameLine();
   if (ImGui::Button("Clear all"))
   {
      bp_handler->Clear();
      selected_breakpoint_ = -1;
      dirty_ = true;
   }
   ImGui::EndGroup();
}

/////////////////////////////////////////////////////////////////////////////
// Memory
/////////////////////////////////////////////////////////////////////////////
MemoryWindow::MemoryWindow(AmigaEmulation* emu_handler) :
   ToolWindow("Memory", emu_handler), start_addr_(0)
{
   address_[0] = '\0';
   pattern_[0] = '\0';
}

void MemoryWindow::Refresh()
{
   const unsigned char* mem = emu_handler_->GetMotherboard()->GetBus()->GetRam();
   lines_.clear();

   unsigned int address = start_addr_;
   for (int i = 0; i < 32; i++)
   {
      std::string line = Format("%8.8X: ", address);
      if (address + 16 <= CHIP_RAM_SIZE)
      {
         std::string ascii;
         for (int j = 0; j < 16; j++, address++)
         {
            const unsigned char b = mem[address];
            line += Format("%2.2X ", b);
            ascii += (b >= 0x20 && b <= 126) ? static_cast<char>(b) : '.';
         }
         line += "   " + ascii;
      }
      else
      {
         address += 16;
      }
      lines_.push_back(line);
   }
}

void MemoryWindow::Search()
{
   // Pattern : hexadecimal bytes, anything else is ignored
   std::vector<unsigned char> pattern;
   int high = -1;
   for (const char* c = pattern_; *c != '\0'; c++)
   {
      if (!isxdigit(static_cast<unsigned char>(*c)))
         continue;
      const int digit = isdigit(static_cast<unsigned char>(*c)) ? *c - '0' : toupper(*c) - 'A' + 10;
      if (high < 0)
         high = digit;
      else
      {
         pattern.push_back(static_cast<unsigned char>((high << 4) | digit));
         high = -1;
      }
   }
   if (pattern.empty() || pattern.size() > CHIP_RAM_SIZE)
      return;

   // Look into memory from current address + 1, then from the beginning
   const unsigned char* mem = emu_handler_->GetMotherboard()->GetBus()->GetRam();
   const unsigned int last = CHIP_RAM_SIZE - static_cast<unsigned int>(pattern.size());
   for (unsigned int i = 1; i <= CHIP_RAM_SIZE; i++)
   {
      const unsigned int address = (start_addr_ + i) % CHIP_RAM_SIZE;
      if (address <= last && memcmp(&mem[address], pattern.data(), pattern.size()) == 0)
      {
         start_addr_ = address;
         search_status_.clear();
         Refresh();
         return;
      }
   }
   search_status_ = "Not found";
}

void MemoryWindow::DrawContent()
{
   ImGui::SetNextItemWidth(100);
   const bool enter = ImGui::InputTextWithHint("##address", "Address", address_, sizeof(address_), ImGuiInputTextFlags_CharsHexadecimal | ImGuiInputTextFlags_EnterReturnsTrue);
   ImGui::SameLine();
   if (ImGui::Button("Set address") || enter)
   {
      unsigned int addr;
      if (ParseHex(address_, addr))
      {
         start_addr_ = addr;
         Refresh();
      }
   }
   ImGui::SameLine(0, 30);
   ImGui::SetNextItemWidth(200);
   const bool search = ImGui::InputTextWithHint("##pattern", "Hex bytes, e.g. 4E75", pattern_, sizeof(pattern_), ImGuiInputTextFlags_EnterReturnsTrue);
   ImGui::SameLine();
   if (ImGui::Button("Search") || search)
      Search();
   if (!search_status_.empty())
   {
      ImGui::SameLine();
      ImGui::TextUnformatted(search_status_.c_str());
   }
   ImGui::SameLine();
   if (ImGui::Button("Refresh"))
      Refresh();

   ImGui::BeginChild("memory", ImVec2(0, 0), ImGuiChildFlags_Borders);
   for (auto& line : lines_)
      ImGui::TextUnformatted(line.c_str());
   ImGui::EndChild();
}

/////////////////////////////////////////////////////////////////////////////
// Copper
/////////////////////////////////////////////////////////////////////////////
CopperWindow::CopperWindow(AmigaEmulation* emu_handler) :
   ToolWindow("Copper", emu_handler)
{
}

void CopperWindow::DecodeList(unsigned int address, std::vector<std::string>& list)
{
   Motherboard* motherboard = emu_handler_->GetMotherboard();
   list.clear();
   for (int count = 0; count < 250; count++)
   {
      const unsigned short instr1 = motherboard->Read16(address);
      const unsigned short instr2 = motherboard->Read16(address + 2);
      list.push_back(Format("%8.8X: ", address) + Decode(instr1, instr2));
      address += 4;
      if (instr1 == 0xFFFF && instr2 == 0xFFFE)
         break;
   }
}

void CopperWindow::Refresh()
{
   Copper* copper = emu_handler_->GetCopper();
   registers_ = {
      { "State", copper->GetState() },
      { "Counter", copper->GetCounter() },
      { "Con", copper->GetCon() },
      { "Address1", copper->GetAddress1() },
      { "Address2", copper->GetAddress2() },
      { "Jmp1", copper->GetJmp1() },
      { "Jmp2", copper->GetJmp2() },
      { "Instruction", copper->GetInstruction() },
      { "instr_1", copper->GetInstruction_1() },
      { "instr_2", copper->GetInstruction_2() },
      { "Dest. Address", copper->GetDestinationAddress() },
      { "RAM Data", copper->GetRAMData() },
      { "VP", copper->GetVP() },
      { "VE", copper->GetVE() },
      { "HP", copper->GetHP() },
      { "HE", copper->GetHE() },
      { "BFD", copper->GetBFD() },
   };
   DecodeList(copper->GetAddress1(), copperlist_1_);
   DecodeList(copper->GetAddress2(), copperlist_2_);
}

std::string CopperWindow::Decode(unsigned short instr1, unsigned short instr2)
{
   std::string str = Format("%4.4X %4.4X", instr1, instr2);
   if (instr1 & 1)
   {
      // Wait / Skip
      str += (instr2 & 0x1) ? " SKIP " : " WAIT (";
      const unsigned short vp = instr1 >> 8;
      const unsigned short ve = (instr2 >> 8) & 0x7F;
      const unsigned short hp = (instr1 & 0xFE) << 2;
      const unsigned short he = (instr2 & 0xFE) << 2;
      str += Format("X:%2.2X(%2.2X); Y:%2.2X(%2.2X)", hp, he, vp, ve);
   }
   else
   {
      // Move
      str += Format(" MOVE #%4.4X", instr2);
      const std::string name = FunctionHelper::GetRegisterName(instr1 & 0x1FF);
      if (!name.empty())
         str += ", " + name;
      else
         str += Format(", $%3.3X", instr1 & 0x1FF);
   }
   return str;
}

void CopperWindow::DrawContent()
{
   if (ImGui::BeginTable("copper_registers", 2, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY, ImVec2(220, 0)))
   {
      ImGui::TableSetupColumn("Register");
      ImGui::TableSetupColumn("Value");
      ImGui::TableSetupScrollFreeze(0, 1);
      ImGui::TableHeadersRow();
      for (auto& reg : registers_)
      {
         ImGui::TableNextRow();
         ImGui::TableNextColumn();
         ImGui::TextUnformatted(reg.first);
         ImGui::TableNextColumn();
         ImGui::Text("%6X", reg.second);
      }
      ImGui::EndTable();
   }

   const float list_width = (ImGui::GetContentRegionAvail().x - 220 - 2 * ImGui::GetStyle().ItemSpacing.x) / 2;
   std::vector<std::string>* lists[2] = { &copperlist_1_, &copperlist_2_ };
   for (int i = 0; i < 2; i++)
   {
      ImGui::SameLine();
      ImGui::BeginGroup();
      ImGui::Text("Copper list %d", i + 1);
      ImGui::BeginChild(i == 0 ? "list1" : "list2", ImVec2(list_width, 0), ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar);
      for (auto& line : *lists[i])
         ImGui::TextUnformatted(line.c_str());
      ImGui::EndChild();
      ImGui::EndGroup();
   }
}

/////////////////////////////////////////////////////////////////////////////
// Disk drives
/////////////////////////////////////////////////////////////////////////////
DiskWindow::DiskWindow(AmigaEmulation* emu_handler) :
   ToolWindow("Disk drives", emu_handler)
{
}

void DiskWindow::Refresh()
{
   Motherboard* motherboard = emu_handler_->GetMotherboard();
   for (int i = 0; i < 4; i++)
   {
      DiskDrive* drive = motherboard->GetDiskController()->GetDiskDrive(i);
      drives_[i].track = static_cast<int>(drive->GetTrack());
      drives_[i].side = static_cast<int>(drive->GetSide());
      drives_[i].head = drive->GetHeadPosition();
      drives_[i].motor = motherboard->GetDriveLed(i);
   }
}

void DiskWindow::DrawContent()
{
   if (ImGui::Button("Refresh"))
      Refresh();
   if (ImGui::BeginTable("drives", 5, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg))
   {
      ImGui::TableSetupColumn("Drive");
      ImGui::TableSetupColumn("Motor");
      ImGui::TableSetupColumn("Track");
      ImGui::TableSetupColumn("Side");
      ImGui::TableSetupColumn("Head");
      ImGui::TableHeadersRow();
      for (int i = 0; i < 4; i++)
      {
         ImGui::TableNextRow();
         ImGui::TableNextColumn();
         ImGui::Text("DF%d:", i);
         ImGui::TableNextColumn();
         ImGui::TextUnformatted(drives_[i].motor ? "on" : "off");
         ImGui::TableNextColumn();
         ImGui::Text("%d", drives_[i].track);
         ImGui::TableNextColumn();
         ImGui::Text("%d", drives_[i].side);
         ImGui::TableNextColumn();
         ImGui::Text("%zu", drives_[i].head);
      }
      ImGui::EndTable();
   }
}
