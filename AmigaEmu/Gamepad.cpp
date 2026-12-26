#include "Gamepad.h"

#include <cstdio>
#include <cstdlib>
#include <SDL3/SDL.h>

#include "imgui.h"
#include "KeyboardLayout.h"

namespace
{
   // Stick or trigger pushed further than this : a button pressed. The switches of a real joystick know nothing between
   const Sint16 AXIS_THRESHOLD = 16000;
   const Sint16 TRIGGER_THRESHOLD = 8000;

   const char* BUTTON_NAMES[] = { "A", "B", "X", "Y", "LB", "RB", "LT", "RT", "Left stick click", "Right stick click" };
   const char* BUTTON_IDS[] = { "a", "b", "x", "y", "lb", "rb", "lt", "rt", "ls", "rs" };
   const char* JOYSTICK_NAMES[] = { "Joystick up", "Joystick down", "Joystick left", "Joystick right", "Fire", "Fire 2" };
   const char* JOYSTICK_IDS[] = { "up", "down", "left", "right", "fire", "fire2" };
   const char* MOUSE_NAMES[] = { "Left mouse button", "Right mouse button", "Middle mouse button" };
   const char* MOUSE_IDS[] = { "mouse_left", "mouse_right", "mouse_middle" };
}

const char* Gamepad::ButtonName(int button)
{
   return BUTTON_NAMES[button];
}

const char* Gamepad::ButtonId(int button)
{
   return BUTTON_IDS[button];
}

// The A500 has two controller ports and a keyboard, a game expects something on each of them : fire and second button,
// up (most games jump with it), the mouse buttons (many wait for the left one), and the most used keys
int Gamepad::DefaultAction(int button)
{
   switch (button)
   {
   case A: return JOYSTICK + 4;
   case B: return JOYSTICK + 5;
   case X: return 0x40;             // Space
   case Y: return JOYSTICK + 0;
   case LB: return 0x45;            // Esc
   case RB: return 0x44;            // Return
   case LT: return MOUSE + 1;
   case RT: return MOUSE + 0;
   default: return NOTHING;
   }
}

const char* Gamepad::ActionName(int action)
{
   if (action >= MOUSE && action < MOUSE + MOUSE_ACTIONS)
      return MOUSE_NAMES[action - MOUSE];
   if (action >= JOYSTICK && action < JOYSTICK + JOYSTICK_ACTIONS)
      return JOYSTICK_NAMES[action - JOYSTICK];
   const int key = KeyboardLayout::Find(action);
   return key >= 0 ? KeyboardLayout::GetName(key) : "Nothing";
}

std::string Gamepad::ActionId(int action)
{
   if (action >= MOUSE && action < MOUSE + MOUSE_ACTIONS)
      return MOUSE_IDS[action - MOUSE];
   if (action >= JOYSTICK && action < JOYSTICK + JOYSTICK_ACTIONS)
      return JOYSTICK_IDS[action - JOYSTICK];
   if (action < 0)
      return "none";
   char id[16];
   snprintf(id, sizeof(id), "key_%02X", action);
   return id;
}

bool Gamepad::ActionFromId(const std::string& id, int& action)
{
   for (int i = 0; i < MOUSE_ACTIONS; i++)
      if (id == MOUSE_IDS[i])
      {
         action = MOUSE + i;
         return true;
      }
   for (int i = 0; i < JOYSTICK_ACTIONS; i++)
      if (id == JOYSTICK_IDS[i])
      {
         action = JOYSTICK + i;
         return true;
      }
   if (id == "none")
   {
      action = NOTHING;
      return true;
   }
   if (id.compare(0, 4, "key_") != 0)
      return false;
   const int code = static_cast<int>(strtol(id.c_str() + 4, nullptr, 16));
   if (KeyboardLayout::Find(code) < 0)
      return false;
   action = code;
   return true;
}

unsigned int Gamepad::ReadButtons(SDL_Gamepad* gamepad)
{
   static const struct { Button button; SDL_GamepadButton sdl; } BUTTONS[] = {
      { A, SDL_GAMEPAD_BUTTON_SOUTH }, { B, SDL_GAMEPAD_BUTTON_EAST }, { X, SDL_GAMEPAD_BUTTON_WEST }, { Y, SDL_GAMEPAD_BUTTON_NORTH },
      { LB, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER }, { RB, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER },
      { LS, SDL_GAMEPAD_BUTTON_LEFT_STICK }, { RS, SDL_GAMEPAD_BUTTON_RIGHT_STICK },
      { MENU, SDL_GAMEPAD_BUTTON_START }, { VIEW, SDL_GAMEPAD_BUTTON_BACK },
      { DPAD_UP, SDL_GAMEPAD_BUTTON_DPAD_UP }, { DPAD_DOWN, SDL_GAMEPAD_BUTTON_DPAD_DOWN },
      { DPAD_LEFT, SDL_GAMEPAD_BUTTON_DPAD_LEFT }, { DPAD_RIGHT, SDL_GAMEPAD_BUTTON_DPAD_RIGHT } };

   unsigned int buttons = 0;
   if (gamepad == nullptr)
      return buttons;
   for (auto& entry : BUTTONS)
      if (SDL_GetGamepadButton(gamepad, entry.sdl))
         buttons |= Bit(entry.button);
   if (SDL_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER) > TRIGGER_THRESHOLD) buttons |= Bit(LT);
   if (SDL_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) > TRIGGER_THRESHOLD) buttons |= Bit(RT);
   const Sint16 x = SDL_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_LEFTX);
   const Sint16 y = SDL_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_LEFTY);
   if (y < -AXIS_THRESHOLD) buttons |= Bit(DPAD_UP);
   if (y > AXIS_THRESHOLD) buttons |= Bit(DPAD_DOWN);
   if (x < -AXIS_THRESHOLD) buttons |= Bit(DPAD_LEFT);
   if (x > AXIS_THRESHOLD) buttons |= Bit(DPAD_RIGHT);
   return buttons;
}

// Drawn, as the font has no icon. Colors of the letters : the ones of an Xbox controller
void Gamepad::Icon(int button)
{
   static const ImU32 COLORS[] = { IM_COL32(110, 200, 80, 255), IM_COL32(235, 85, 75, 255), IM_COL32(80, 150, 240, 255), IM_COL32(245, 195, 60, 255) };
   static const char* LABELS[] = { "A", "B", "X", "Y", "LB", "RB", "LT", "RT", "LS", "RS" };
   const ImU32 white = IM_COL32(225, 225, 225, 255);
   const ImU32 dark = IM_COL32(35, 35, 40, 255);

   ImDrawList* draw = ImGui::GetWindowDrawList();
   const float h = ImGui::GetTextLineHeight() * 1.25f;
   const bool letter = button <= Y;
   const float w = (button >= LB && button <= RT) ? h * 1.4f : h;
   const ImVec2 p = ImGui::GetCursorScreenPos();
   const ImVec2 end(p.x + w, p.y + h), center(p.x + w / 2, p.y + h / 2);
   const float line = h * 0.09f;

   if (button == DPAD)
   {
      const float arm = h * 0.17f;
      draw->AddRectFilled(ImVec2(center.x - arm, p.y), ImVec2(center.x + arm, end.y), white, line);
      draw->AddRectFilled(ImVec2(p.x, center.y - arm), ImVec2(end.x, center.y + arm), white, line);
   }
   else
   {
      if (button >= LB && button <= RT)
         draw->AddRectFilled(p, end, white, h * 0.3f);
      else
         draw->AddCircleFilled(center, h / 2, letter ? COLORS[button] : white);
      if (button == MENU)
      {
         for (int i = -1; i <= 1; i++)
            draw->AddLine(ImVec2(center.x - h * 0.24f, center.y + i * h * 0.17f), ImVec2(center.x + h * 0.24f, center.y + i * h * 0.17f), dark, line);
      }
      else if (button == VIEW)
      {
         const float s = h * 0.15f;
         draw->AddRect(ImVec2(center.x - s * 1.7f, center.y - s * 1.7f), ImVec2(center.x + s * 0.7f, center.y + s * 0.7f), dark, 0, 0, line);
         draw->AddRectFilled(ImVec2(center.x - s * 0.7f, center.y - s * 0.7f), ImVec2(center.x + s * 1.7f, center.y + s * 1.7f), white);
         draw->AddRect(ImVec2(center.x - s * 0.7f, center.y - s * 0.7f), ImVec2(center.x + s * 1.7f, center.y + s * 1.7f), dark, 0, 0, line);
      }
      else
      {
         const char* label = (button == RIGHT_STICK) ? "R" : LABELS[button];
         const float size = ImGui::GetFontSize() * (letter || button == RIGHT_STICK ? 1.0f : 0.85f);
         const ImVec2 text = ImGui::GetFont()->CalcTextSizeA(size, 1000.0f, 0.0f, label);
         draw->AddText(nullptr, size, ImVec2(center.x - text.x / 2, center.y - text.y / 2), dark, label);
      }
   }
   ImGui::Dummy(ImVec2(w, h));
}

void Gamepad::Hints(const Hint* hints, int count)
{
   const float offset = ImGui::GetTextLineHeight() * 0.125f;
   for (int i = 0; i < count; i++)
   {
      if (i > 0)
         ImGui::SameLine(0, ImGui::GetFontSize() * 1.2f);
      Icon(hints[i].button);
      ImGui::SameLine(0, ImGui::GetFontSize() * 0.4f);
      ImGui::SetCursorPosY(ImGui::GetCursorPosY() + offset);
      ImGui::TextUnformatted(hints[i].text);
   }
}
