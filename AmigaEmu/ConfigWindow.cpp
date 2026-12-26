// Configuration : machine (model, Kickstart, memory), controller ports and joystick emulation

#include "Application.h"

#include <algorithm>
#include <iterator>
#include <SDL3/SDL.h>

#include "imgui.h"
#include "imgui_stdlib.h"
#include "ControllerPort.h"
#include "KeyboardLayout.h"

namespace
{
   const unsigned char JOYSTICK_BITS[JoystickKeys::ACTION_COUNT] = {
      ControllerPort::UP, ControllerPort::DOWN, ControllerPort::LEFT, ControllerPort::RIGHT,
      ControllerPort::FIRE, ControllerPort::FIRE2 };

   const char* SlowRamLabel(unsigned int kb)
   {
      switch (kb)
      {
      case 0: return "None";
      case 512: return "512 KB (A501)";
      case 1024: return "1 MB";
      case 1536: return "1.5 MB";
      default: return "?";
      }
   }

   int KeySet(PortInput input)
   {
      return input == PortInput::KEYS_A ? 0 : input == PortInput::KEYS_B ? 1 : -1;
   }
}

/////////////////////////////////////////////////////////////////////////////
// Apply
/////////////////////////////////////////////////////////////////////////////
void Application::ApplyConfig(const Configuration& config)
{
   config_ = config;
   SaveConfig();

   running_.port[0] = config_.port[0];
   running_.port[1] = config_.port[1];
   running_.keys[0] = config_.keys[0];
   running_.keys[1] = config_.keys[1];
   std::copy(std::begin(config_.pad), std::end(config_.pad), running_.pad);
   running_.stick_mouse_speed = config_.stick_mouse_speed;
   ApplyPorts();
   running_.drive_volume = config_.drive_volume;
   emu_handler_->GetMotherboard()->GetSoundMixer()->SetDriveVolume(running_.drive_volume);

   // New machine : power off, then on
   if (!config_.SameMachine(running_) || rom_missing_)
   {
      running_.model = config_.model;
      running_.rom_path = config_.rom_path;
      running_.slow_ram_kb = config_.slow_ram_kb;
      running_.df1 = config_.df1;
      ReleaseAllKeys();
      emu_handler_->PowerOn(running_.rom_path, running_.slow_ram_kb, running_.df1);
      if (rom_missing_)
      {
         rom_missing_ = false;
         emu_handler_->Run();
      }
   }
}

void Application::ApplyPorts()
{
   HardwareInterface* hardware = emu_handler_->GetHardwareIO();
   for (unsigned int port = 0; port < 2; port++)
   {
      PortDevice device = PortDevice::JOYSTICK;
      if (running_.port[port] == PortInput::NONE)
         device = PortDevice::NONE;
      else if (running_.port[port] == PortInput::MOUSE)
         device = PortDevice::MOUSE;
      hardware->SetPortDevice(port, device);
   }
}

/////////////////////////////////////////////////////////////////////////////
// Joysticks
/////////////////////////////////////////////////////////////////////////////
bool Application::IsJoystickKey(int scancode) const
{
   for (int port = 0; port < 2; port++)
   {
      const int set = KeySet(running_.port[port]);
      if (set < 0)
         continue;
      for (int action = 0; action < JoystickKeys::ACTION_COUNT; action++)
         if (running_.keys[set].scancode[action] == scancode)
            return true;
   }
   return false;
}

// Every frame of the user interface : state of the joysticks from the keyboard and the game controller
void Application::UpdateJoysticks()
{
   const bool* keys = SDL_GetKeyboardState(nullptr);
   // Not while typing in a window of the user interface, or choosing a key
   const bool keyboard = SDL_GetKeyboardFocus() == window_ && !ImGui::GetIO().WantCaptureKeyboard && capture_set_ < 0;

   HardwareInterface* hardware = emu_handler_->GetHardwareIO();
   for (unsigned int port = 0; port < 2; port++)
   {
      unsigned char state = 0;
      const int set = KeySet(running_.port[port]);
      if (set >= 0 && keyboard)
      {
         for (int action = 0; action < JoystickKeys::ACTION_COUNT; action++)
            if (keys[running_.keys[set].scancode[action]])
               state |= JOYSTICK_BITS[action];
      }
      // The controller works without configuration, along with the keys of port 2
      if (running_.port[port] == PortInput::GAMEPAD || (port == 1 && set >= 0 && running_.port[0] != PortInput::GAMEPAD))
         state |= pad_joystick_;
      // Up and down (or left and right) together : impossible with a real stick
      if ((state & (ControllerPort::UP | ControllerPort::DOWN)) == (ControllerPort::UP | ControllerPort::DOWN))
         state &= ~(ControllerPort::UP | ControllerPort::DOWN);
      if ((state & (ControllerPort::LEFT | ControllerPort::RIGHT)) == (ControllerPort::LEFT | ControllerPort::RIGHT))
         state &= ~(ControllerPort::LEFT | ControllerPort::RIGHT);
      if (running_.port[port] != PortInput::MOUSE && running_.port[port] != PortInput::NONE)
         hardware->SetJoystick(port, state | scripted_joystick_[port]);
   }
}

/////////////////////////////////////////////////////////////////////////////
// Window
/////////////////////////////////////////////////////////////////////////////
void Application::DrawConfigWindow()
{
   if (!show_config_)
      return;

   // Fullscreen : large text, the whole screen is needed. Its size is not the one kept for the window
   const ImGuiViewport* viewport = ImGui::GetMainViewport();
   const ImGuiCond when = fullscreen_ ? ImGuiCond_Always : ImGuiCond_FirstUseEver;
   ImGui::SetNextWindowSize(fullscreen_ ? ImVec2(viewport->WorkSize.x * 0.9f, viewport->WorkSize.y * 0.92f) : ImVec2(600, 500), when);
   ImGui::SetNextWindowPos(viewport->GetCenter(), when, ImVec2(0.5f, 0.5f));
   if (!ImGui::Begin(fullscreen_ ? "Configuration###fullscreen_config" : "Configuration", &show_config_,
      ImGuiWindowFlags_NoCollapse | (fullscreen_ ? ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoMove : 0)))
   {
      ImGui::End();
      return;
   }

   if (ImGui::IsWindowAppearing())
      ImGui::SetWindowFocus();
   const bool focused = ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows) && !file_browser_.IsOpen();
   // LB, RB : previous and next tab
   int tab = -1;
   if (focused && !ui_busy_ && IsGamepadForMenu())
   {
      if (ImGui::IsKeyPressed(ImGuiKey_GamepadL1, false))
         tab = (config_tab_ + CONFIG_TABS - 1) % CONFIG_TABS;
      if (ImGui::IsKeyPressed(ImGuiKey_GamepadR1, false))
         tab = (config_tab_ + 1) % CONFIG_TABS;
   }

   // Description of the ROM chosen, read again when the path changes
   if (rom_info_path_ != config_edit_.rom_path)
   {
      rom_info_path_ = config_edit_.rom_path;
      rom_info_ = RomInfo::FromFile(rom_info_path_);
   }

   const float buttons_height = ImGui::GetFrameHeightWithSpacing() * (IsGamepadForMenu() ? 3 : 2) + ImGui::GetStyle().ItemSpacing.y;
   if (ImGui::BeginChild("tabs", ImVec2(0, -buttons_height), ImGuiChildFlags_NavFlattened))
   {
      if (ImGui::BeginTabBar("config_tabs"))
      {
         static const struct { const char* name; void (Application::*draw)(); } TABS[CONFIG_TABS] = {
            { "Machine", &Application::DrawMachineTab },
            { "Controller ports", &Application::DrawPortsTab },
            { "Game controller", &Application::DrawGamepadTab },
            { "Sound", &Application::DrawSoundTab } };
         for (int i = 0; i < CONFIG_TABS; i++)
         {
            if (ImGui::BeginTabItem(TABS[i].name, nullptr, i == tab ? ImGuiTabItemFlags_SetSelected : 0))
            {
               config_tab_ = i;
               (this->*TABS[i].draw)();
               ImGui::EndTabItem();
            }
         }
         ImGui::EndTabBar();
      }
   }
   ImGui::EndChild();

   ImGui::Separator();
   const bool power_cycle = !config_edit_.SameMachine(running_) || rom_missing_;
   if (power_cycle)
      ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.3f, 1.0f), "The machine changes : the Amiga will be switched off and on.");
   else
      ImGui::TextDisabled("Saved in %s", ConfigPath("config.ini").c_str());

   ImGui::BeginDisabled(!rom_info_.valid);
   if (ImGui::Button("OK", ImVec2(100, 0)))
   {
      ApplyConfig(config_edit_);
      show_config_ = false;
   }
   ImGui::SameLine();
   if (ImGui::Button("Apply", ImVec2(100, 0)))
      ApplyConfig(config_edit_);
   ImGui::EndDisabled();
   ImGui::SameLine();
   if (ImGui::Button("Cancel", ImVec2(100, 0)))
      show_config_ = false;
   if (IsGamepadForMenu())
   {
      static const Gamepad::Hint HINTS[] = { { Gamepad::A, "Select" }, { Gamepad::B, "Cancel" }, { Gamepad::LB, "" }, { Gamepad::RB, "Tabs" } };
      Gamepad::Hints(HINTS, IM_ARRAYSIZE(HINTS));
      if (focused && !ui_busy_ && capture_set_ < 0 && ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false))
         show_config_ = false;
   }

   ImGui::End();
   if (!show_config_)
      capture_set_ = capture_action_ = -1;
}

void Application::DrawMachineTab()
{
   const float label_width = ImGui::CalcTextSize("Kickstart ROM").x + ImGui::GetStyle().ItemSpacing.x * 2;

   // Model
   const AmigaModel* current = &Configuration::MODELS[0];
   for (int i = 0; i < Configuration::MODEL_COUNT; i++)
      if (config_edit_.model == Configuration::MODELS[i].id)
         current = &Configuration::MODELS[i];
   ImGui::AlignTextToFramePadding();
   ImGui::Text("Model");
   ImGui::SameLine(label_width);
   ImGui::SetNextItemWidth(-1);
   if (ImGui::BeginCombo("##model", current->label))
   {
      for (int i = 0; i < Configuration::MODEL_COUNT; i++)
      {
         const AmigaModel& model = Configuration::MODELS[i];
         ImGui::BeginDisabled(!model.supported);
         if (ImGui::Selectable(model.label, &model == current))
            config_edit_.model = model.id;
         ImGui::EndDisabled();
      }
      ImGui::EndCombo();
   }
   ImGui::Indent(label_width);
   ImGui::TextDisabled("Chipset OCS (Agnus 8371, Denise 8362), PAL 50 Hz, 68000 at 7.09 MHz");
   ImGui::Unindent(label_width);

   // Kickstart
   ImGui::Spacing();
   ImGui::AlignTextToFramePadding();
   ImGui::Text("Kickstart ROM");
   ImGui::SameLine(label_width);
   const float browse_width = ImGui::CalcTextSize("Browse...").x + ImGui::GetStyle().FramePadding.x * 2;
   ImGui::SetNextItemWidth(-browse_width - ImGui::GetStyle().ItemSpacing.x);
   ImGui::InputText("##rom", &config_edit_.rom_path);
   ImGui::SameLine();
   if (ImGui::Button("Browse..."))
      AskRom();
   ImGui::Indent(label_width);
   if (!rom_info_.valid)
      ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "%s", rom_info_.error.c_str());
   else if (!rom_info_.checksum_ok)
      ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.3f, 1.0f), "%s", rom_info_.Description().c_str());
   else
      ImGui::TextColored(ImVec4(0.5f, 1.0f, 0.5f, 1.0f), "%s", rom_info_.Description().c_str());
   if (rom_info_.valid && rom_info_.version >= 36)
      ImGui::TextDisabled("Kickstart 2.0 and later : not tested with this emulator yet.");
   ImGui::Unindent(label_width);

   // Memory
   ImGui::Spacing();
   ImGui::AlignTextToFramePadding();
   ImGui::Text("Chip RAM");
   ImGui::SameLine(label_width);
   ImGui::Text("512 KB");
   ImGui::SameLine();
   ImGui::TextDisabled("(1 MB needs the ECS Agnus)");

   ImGui::AlignTextToFramePadding();
   ImGui::Text("Slow RAM");
   ImGui::SameLine(label_width);
   ImGui::SetNextItemWidth(200);
   if (ImGui::BeginCombo("##slow", SlowRamLabel(config_edit_.slow_ram_kb)))
   {
      for (int i = 0; i < Configuration::SLOW_RAM_SIZE_COUNT; i++)
      {
         const unsigned int kb = Configuration::SLOW_RAM_SIZES[i];
         if (ImGui::Selectable(SlowRamLabel(kb), kb == config_edit_.slow_ram_kb))
            config_edit_.slow_ram_kb = kb;
      }
      ImGui::EndCombo();
   }
   ImGui::SameLine();
   ImGui::TextDisabled("at $C00000");

   ImGui::AlignTextToFramePadding();
   ImGui::Text("Fast RAM");
   ImGui::SameLine(label_width);
   ImGui::TextDisabled("None (not emulated)");

   // Disk drives
   ImGui::Spacing();
   ImGui::AlignTextToFramePadding();
   ImGui::Text("Disk drives");
   ImGui::SameLine(label_width);
   ImGui::Checkbox("External drive (df1)", &config_edit_.df1);
}

void Application::DrawSoundTab()
{
   const float label_width = ImGui::CalcTextSize("Disk drive").x + ImGui::GetStyle().ItemSpacing.x * 2;
   ImGui::AlignTextToFramePadding();
   ImGui::Text("Disk drive");
   ImGui::SameLine(label_width);
   ImGui::SetNextItemWidth(260);
   ImGui::SliderInt("##drive_volume", &config_edit_.drive_volume, 0, 100, config_edit_.drive_volume == 0 ? "Off" : "%d %%", ImGuiSliderFlags_AlwaysClamp);
   ImGui::Indent(label_width);
   ImGui::TextDisabled("Motor, head, disk inserted and ejected. Not in the WAV records.");
   ImGui::Unindent(label_width);
}

// What the buttons of the game controller do on the Amiga
void Application::DrawGamepadTab()
{
   ImGui::TextDisabled("%s", gamepad_ != nullptr ? SDL_GetGamepadName(gamepad_) : "No game controller connected");
   static const Gamepad::Hint HINTS[] = { { Gamepad::DPAD, "Joystick" }, { Gamepad::RIGHT_STICK, "Mouse" },
      { Gamepad::MENU, "Menu" }, { Gamepad::VIEW, "Amiga keyboard" } };
   Gamepad::Hints(HINTS, IM_ARRAYSIZE(HINTS));
   ImGui::Spacing();

   if (ImGui::BeginTable("pad", 2, ImGuiTableFlags_SizingStretchSame))
   {
      for (int button = 0; button < Gamepad::BIND_COUNT; button++)
      {
         ImGui::TableNextColumn();
         ImGui::PushID(button);
         const float left = ImGui::GetCursorPosX();
         Gamepad::Icon(button);
         ImGui::SameLine();
         ImGui::SetCursorPosX(left + ImGui::GetFontSize() * 2.6f);
         ImGui::SetNextItemWidth(-ImGui::GetFontSize());
         if (ImGui::BeginCombo("##action", Gamepad::ActionName(config_edit_.pad[button]), ImGuiComboFlags_HeightLarge))
         {
            auto choice = [&](int action)
            {
               const bool selected = config_edit_.pad[button] == action;
               if (ImGui::Selectable(Gamepad::ActionName(action), selected))
                  config_edit_.pad[button] = action;
               if (selected)
                  ImGui::SetItemDefaultFocus();
            };
            choice(Gamepad::NOTHING);
            ImGui::SeparatorText("Joystick");
            for (int i = 0; i < Gamepad::JOYSTICK_ACTIONS; i++)
               choice(Gamepad::JOYSTICK + i);
            ImGui::SeparatorText("Mouse");
            for (int i = 0; i < Gamepad::MOUSE_ACTIONS; i++)
               choice(Gamepad::MOUSE + i);
            ImGui::SeparatorText("Amiga keyboard");
            for (int i = 0; i < KeyboardLayout::GetKeyCount(); i++)
               choice(KeyboardLayout::GetKey(i).code);
            ImGui::EndCombo();
         }
         ImGui::PopID();
      }
      ImGui::EndTable();
   }

   ImGui::Spacing();
   ImGui::AlignTextToFramePadding();
   ImGui::Text("Mouse speed");
   ImGui::SameLine();
   ImGui::SetNextItemWidth(ImGui::GetFontSize() * 16);
   ImGui::SliderInt("##mouse_speed", &config_edit_.stick_mouse_speed, 10, 300, "%d %%", ImGuiSliderFlags_AlwaysClamp);
   ImGui::SameLine();
   if (ImGui::Button("Defaults"))
      config_edit_.SetDefaultPad();
}

void Application::DrawPortsTab()
{
   const float label_width = ImGui::CalcTextSize("Port 2 (joystick)").x + ImGui::GetStyle().ItemSpacing.x * 2;

   for (int port = 0; port < 2; port++)
   {
      ImGui::PushID(port);
      ImGui::AlignTextToFramePadding();
      ImGui::Text(port == 0 ? "Port 1 (mouse)" : "Port 2 (joystick)");
      ImGui::SameLine(label_width);
      ImGui::SetNextItemWidth(260);
      if (ImGui::BeginCombo("##port", Configuration::PortInputName(config_edit_.port[port])))
      {
         for (int i = 0; i < static_cast<int>(PortInput::COUNT); i++)
         {
            const PortInput input = static_cast<PortInput>(i);
            if (ImGui::Selectable(Configuration::PortInputName(input), input == config_edit_.port[port]))
               config_edit_.port[port] = input;
         }
         ImGui::EndCombo();
      }
      ImGui::PopID();
   }

   ImGui::Spacing();
   ImGui::TextDisabled("A game controller also works along with the keys of port 2 (see its tab)");

   // Key sets
   ImGui::Spacing();
   ImGui::SeparatorText("Joystick keys");
   ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
   ImGui::TextWrapped("Click a key, then press the new one (Escape : no change). These keys no longer reach the Amiga keyboard while a port uses their set.");
   ImGui::PopStyleColor();
   if (ImGui::BeginTable("keys", 3, ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingStretchSame))
   {
      ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, ImGui::CalcTextSize("Fire 2").x * 1.5f);
      ImGui::TableSetupColumn("Keys A");
      ImGui::TableSetupColumn("Keys B");
      ImGui::TableHeadersRow();
      for (int action = 0; action < JoystickKeys::ACTION_COUNT; action++)
      {
         ImGui::TableNextRow();
         ImGui::TableNextColumn();
         ImGui::AlignTextToFramePadding();
         ImGui::Text("%s", JoystickKeys::ActionName(action));
         for (int set = 0; set < 2; set++)
         {
            ImGui::TableNextColumn();
            ImGui::PushID(set * 16 + action);
            const bool capturing = (capture_set_ == set && capture_action_ == action);
            const char* name = capturing ? "Press a key..." :
               SDL_GetScancodeName(static_cast<SDL_Scancode>(config_edit_.keys[set].scancode[action]));
            if (ImGui::Button(name[0] != '\0' ? name : "?", ImVec2(-1, 0)))
            {
               capture_set_ = set;
               capture_action_ = action;
            }
            ImGui::PopID();
         }
      }
      ImGui::TableNextRow();
      ImGui::TableNextColumn();
      for (int set = 0; set < 2; set++)
      {
         ImGui::TableNextColumn();
         ImGui::PushID(100 + set);
         if (ImGui::Button("Defaults", ImVec2(-1, 0)))
            config_edit_.keys[set] = Configuration::DefaultKeys(set);
         ImGui::PopID();
      }
      ImGui::EndTable();
   }
}
