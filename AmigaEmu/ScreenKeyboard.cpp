#include "ScreenKeyboard.h"

#include <algorithm>

#include "imgui.h"
#include "Gamepad.h"
#include "KeyboardLayout.h"

namespace
{
   const int CAPS_LOCK = 0x62;
   const int SPACE = 0x40;

   // Same shortcuts as the keyboard of an Xbox
   const struct { Gamepad::Button button; int code; } SHORTCUTS[] = {
      { Gamepad::X, 0x41 },         // Backspace
      { Gamepad::Y, SPACE },
      { Gamepad::MENU, 0x44 },      // Return
      { Gamepad::LB, 0x4F },        // Cursor left
      { Gamepad::RB, 0x4E },        // Cursor right
      { Gamepad::LT, 0x60 },        // Left Shift
   };

   // Selection moved again while the d-pad is held, in ms
   const unsigned int REPEAT_DELAY = 350;
   const unsigned int REPEAT_PERIOD = 90;
}

void ScreenKeyboard::Open()
{
   open_ = true;
   if (selected_ < 0)
   {
      selected_ = KeyboardLayout::Find(SPACE);
      const KeyboardLayout::Key& key = KeyboardLayout::GetKey(selected_);
      column_ = key.x + key.width / 2;
   }
}

void ScreenKeyboard::Close()
{
   open_ = false;
   shortcuts_ = 0;
   held_ = -1;
   for (int code = 0; code < CODE_COUNT; code++)
      latched_[code] &= (code == CAPS_LOCK);
}

bool ScreenKeyboard::IsDown(int code) const
{
   if (latched_[code] || held_ == code)
      return true;
   for (auto& shortcut : SHORTCUTS)
      if (shortcut.code == code && (shortcuts_ & Gamepad::Bit(shortcut.button)))
         return true;
   return false;
}

void ScreenKeyboard::Press(int code)
{
   Release();
   if (code == CAPS_LOCK || KeyboardLayout::IsQualifier(code))
      latched_[code] = !latched_[code];
   else
      held_ = code;
}

void ScreenKeyboard::Release()
{
   if (held_ < 0)
      return;
   held_ = -1;
   for (int code = 0; code < CODE_COUNT; code++)
      latched_[code] &= !KeyboardLayout::IsQualifier(code);
}

void ScreenKeyboard::Update(unsigned int pressed, unsigned int new_buttons, unsigned long long now)
{
   if (!open_)
      return;
   shortcuts_ = pressed;

   static const Gamepad::Button DIRECTIONS[] = { Gamepad::DPAD_UP, Gamepad::DPAD_DOWN, Gamepad::DPAD_LEFT, Gamepad::DPAD_RIGHT };
   bool moved = false;
   for (int i = 0; i < 4; i++)
   {
      const unsigned int bit = Gamepad::Bit(DIRECTIONS[i]);
      const bool first = (new_buttons & bit) != 0;
      if (!first && !((pressed & bit) && now >= repeat_time_))
         continue;
      selected_ = KeyboardLayout::Next(selected_, static_cast<KeyboardLayout::Direction>(i), column_);
      repeat_time_ = now + (first ? REPEAT_DELAY : REPEAT_PERIOD);
      moved = true;
   }

   if (new_buttons & Gamepad::Bit(Gamepad::A))
   {
      Press(KeyboardLayout::GetKey(selected_).code);
      held_by_touch_ = false;
   }
   else if (held_ >= 0 && !held_by_touch_ && (moved || !(pressed & Gamepad::Bit(Gamepad::A))))
      Release();

   if (new_buttons & Gamepad::Bit(Gamepad::RS))
      at_top_ = !at_top_;
   if (new_buttons & (Gamepad::Bit(Gamepad::B) | Gamepad::Bit(Gamepad::VIEW)))
      Close();
}

void ScreenKeyboard::Draw()
{
   if (!open_)
      return;

   const ImGuiViewport* viewport = ImGui::GetMainViewport();
   const ImGuiStyle& style = ImGui::GetStyle();
   const float width = viewport->WorkSize.x * 0.96f;
   const float unit = (width - style.WindowPadding.x * 2) / KeyboardLayout::WIDTH;
   const float margin = viewport->WorkSize.y * 0.02f;
   ImGui::SetNextWindowPos(ImVec2(viewport->WorkPos.x + viewport->WorkSize.x / 2,
      at_top_ ? viewport->WorkPos.y + margin : viewport->WorkPos.y + viewport->WorkSize.y - margin),
      ImGuiCond_Always, ImVec2(0.5f, at_top_ ? 0.0f : 1.0f));
   ImGui::SetNextWindowSize(ImVec2(width, 0));
   ImGui::SetNextWindowBgAlpha(0.8f);
   ImGui::Begin("##screen_keyboard", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoNav |
      ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoFocusOnAppearing);

   static const Gamepad::Hint HINTS[] = { { Gamepad::A, "Key" }, { Gamepad::B, "Close" }, { Gamepad::X, "<-" }, { Gamepad::Y, "Space" },
      { Gamepad::MENU, "Return" }, { Gamepad::LT, "Shift" }, { Gamepad::LB, "Left" }, { Gamepad::RB, "Right" }, { Gamepad::RS, "Move" } };
   Gamepad::Hints(HINTS, IM_ARRAYSIZE(HINTS));

   ImDrawList* draw = ImGui::GetWindowDrawList();
   const ImVec2 origin = ImGui::GetCursorScreenPos();
   const float gap = unit * 0.05f;
   bool touched = false;
   for (int i = 0; i < KeyboardLayout::GetKeyCount(); i++)
   {
      const KeyboardLayout::Key& key = KeyboardLayout::GetKey(i);
      const ImVec2 min(origin.x + key.x * unit + gap, origin.y + key.y * unit + gap);
      const ImVec2 max(origin.x + (key.x + key.width) * unit - gap, origin.y + (key.y + key.height) * unit - gap);

      ImGui::SetCursorScreenPos(min);
      ImGui::PushID(i);
      ImGui::InvisibleButton("key", ImVec2(max.x - min.x, max.y - min.y));
      ImGui::PopID();
      if (ImGui::IsItemActivated())
      {
         selected_ = i;
         column_ = key.x + key.width / 2;
         Press(key.code);
         held_by_touch_ = true;
      }
      touched |= ImGui::IsItemActive();

      const bool down = IsDown(key.code);
      draw->AddRectFilled(min, max, down ? IM_COL32(90, 170, 80, 255) : IM_COL32(222, 214, 196, 255), unit * 0.12f);
      if (i == selected_)
         draw->AddRect(min, max, IM_COL32(255, 140, 0, 255), unit * 0.12f, 0, unit * 0.1f);
      float size = std::min(ImGui::GetFontSize(), unit * 0.5f);
      ImVec2 text = ImGui::GetFont()->CalcTextSizeA(size, 1000.0f, 0.0f, key.label);
      const float room = max.x - min.x - gap * 4;
      if (text.x > room)
      {
         size *= room / text.x;
         text = ImGui::GetFont()->CalcTextSizeA(size, 1000.0f, 0.0f, key.label);
      }
      draw->AddText(nullptr, size, ImVec2((min.x + max.x - text.x) / 2, (min.y + max.y - text.y) / 2), IM_COL32(30, 30, 30, 255), key.label);
   }
   if (held_by_touch_ && !touched)
   {
      Release();
      held_by_touch_ = false;
   }
   ImGui::SetCursorScreenPos(origin);
   ImGui::Dummy(ImVec2(KeyboardLayout::WIDTH * unit, KeyboardLayout::HEIGHT * unit));
   ImGui::End();
}
