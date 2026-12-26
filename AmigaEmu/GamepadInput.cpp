// Game controller : drives the joystick, the mouse and the keyboard of the Amiga, or the menus

#include "Application.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <SDL3/SDL.h>

#include "imgui.h"
#include "imgui_impl_sdl3.h"
#include "ControllerPort.h"

namespace
{
   // Counts per second with the stick fully pushed, at 100 %. A real mouse gives about 200 counts per inch
   const float MOUSE_SPEED = 400.0f;
}

// A controller connected or removed
void Application::OpenGamepads()
{
   const SDL_JoystickID selected = gamepad_ != nullptr ? SDL_GetGamepadID(gamepad_) : 0;
   int count = 0;
   SDL_JoystickID* ids = SDL_GetGamepads(&count);
   std::vector<SDL_Gamepad*> opened;
   for (int i = 0; i < count; i++)
      if (SDL_Gamepad* gamepad = SDL_OpenGamepad(ids[i]))      // Already open : one more reference
         opened.push_back(gamepad);
   SDL_free(ids);
   CloseGamepads();
   gamepads_ = std::move(opened);

   SDL_Gamepad* next = gamepads_.empty() ? nullptr : gamepads_[0];
   for (SDL_Gamepad* gamepad : gamepads_)
      if (SDL_GetGamepadID(gamepad) == selected)
         next = gamepad;
   SelectGamepad(next);
   if (selected == 0 && gamepad_ != nullptr && fullscreen_ && SDL_GetTicks() >= message_end_)
   {
      message_ = "Menu button : menu.  View button : Amiga keyboard.";
      message_end_ = SDL_GetTicks() + 8000;
   }
}

void Application::CloseGamepads()
{
   SelectGamepad(nullptr);
   for (SDL_Gamepad* gamepad : gamepads_)
      SDL_CloseGamepad(gamepad);
   gamepads_.clear();
}

void Application::SelectGamepad(SDL_Gamepad* gamepad)
{
   if (gamepad == gamepad_)
      return;
   gamepad_ = gamepad;
   ImGui_ImplSDL3_SetGamepadMode(ImGui_ImplSDL3_GamepadMode_Manual, &gamepad_, gamepad_ != nullptr ? 1 : 0);
}

// Every frame of the user interface
void Application::UpdateGamepad()
{
   const unsigned long long now = SDL_GetTicksNS();
   const float elapsed = std::min((now - pad_time_) / 1e9f, 0.1f);
   pad_time_ = now;

   // A button that closed a menu does not fire in the game, and the other way round
   const unsigned int held = Gamepad::ReadButtons(gamepad_);
   const bool in_menu = IsGamepadForMenu();
   if (in_menu != pad_in_menu_)
   {
      pad_in_menu_ = in_menu;
      pad_ignored_ = held;
      // What A would choose is always shown, and not what is under the pointer of the host
      ImGuiIO& io = ImGui::GetIO();
      io.ConfigNavCursorVisibleAlways = in_menu;
      if (in_menu)
         io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
   }
   pad_ignored_ &= held;
   const unsigned int pressed = held & ~pad_ignored_;
   const unsigned int new_buttons = pressed & ~pad_pressed_;
   pad_pressed_ = pressed;

   unsigned int buttons = 0;           // The ones for the Amiga
   if (in_menu)
   {
      // Dear ImGui reads the controller by itself. Menu closes the menu, as it opened it
      if ((new_buttons & Gamepad::Bit(Gamepad::MENU)) && game_menu_ && !show_config_ && !file_browser_.IsOpen())
         ToggleGameMenu();
      if (capture_set_ >= 0 && new_buttons != 0)
         capture_set_ = capture_action_ = -1;
   }
   else if (screen_keyboard_.IsOpen())
   {
      screen_keyboard_.Update(pressed, new_buttons, SDL_GetTicks());
      if (screen_keyboard_.IsOpen())
         buttons = pressed & Gamepad::Bit(Gamepad::RT);     // The mouse still works
      else
         pad_ignored_ |= held;
   }
   else if (new_buttons & Gamepad::Bit(Gamepad::MENU))
   {
      ToggleGameMenu();
   }
   else if (new_buttons & Gamepad::Bit(Gamepad::VIEW))
   {
      screen_keyboard_.Open();
      pad_ignored_ |= held;
   }
   else
   {
      buttons = pressed;
   }

   // Joystick : four switches for the directions, one or two for the buttons
   unsigned char joystick = 0;
   if (buttons & Gamepad::Bit(Gamepad::DPAD_UP)) joystick |= ControllerPort::UP;
   if (buttons & Gamepad::Bit(Gamepad::DPAD_DOWN)) joystick |= ControllerPort::DOWN;
   if (buttons & Gamepad::Bit(Gamepad::DPAD_LEFT)) joystick |= ControllerPort::LEFT;
   if (buttons & Gamepad::Bit(Gamepad::DPAD_RIGHT)) joystick |= ControllerPort::RIGHT;
   bool keys[128] = {};
   bool mouse[Gamepad::MOUSE_ACTIONS] = {};
   for (int button = 0; button < Gamepad::BIND_COUNT; button++)
   {
      if (!(buttons & Gamepad::Bit(static_cast<Gamepad::Button>(button))))
         continue;
      const int action = running_.pad[button];
      if (action >= Gamepad::MOUSE)
         mouse[action - Gamepad::MOUSE] = true;
      else if (action >= Gamepad::JOYSTICK)
         joystick |= static_cast<unsigned char>(1 << (action - Gamepad::JOYSTICK));
      else if (action >= 0)
         keys[action] = true;
   }
   pad_joystick_ = joystick;
   for (int code = 0; code < 128; code++)
   {
      SetKey(code, PAD_BUTTONS, keys[code]);
      SetKey(code, SCREEN_KEYBOARD, !in_menu && screen_keyboard_.IsDown(code));
   }

   // Mouse : the stick turns the wheels of the ball
   HardwareInterface* hardware = emu_handler_->GetHardwareIO();
   for (int button = 0; button < Gamepad::MOUSE_ACTIONS; button++)
      hardware->MouseClick(button, mouse[button], HardwareInterface::GAMEPAD_MOUSE);
   if (gamepad_ != nullptr && !in_menu && !game_menu_)
   {
      const float x = SDL_GetGamepadAxis(gamepad_, SDL_GAMEPAD_AXIS_RIGHTX) / 32767.0f;
      const float y = SDL_GetGamepadAxis(gamepad_, SDL_GAMEPAD_AXIS_RIGHTY) / 32767.0f;
      const float speed = MOUSE_SPEED * running_.stick_mouse_speed / 100;
      pad_mouse_x_ += ControllerPort::StickToMouse(x, y, speed) * elapsed;
      pad_mouse_y_ += ControllerPort::StickToMouse(y, x, speed) * elapsed;
      const float counts_x = std::trunc(pad_mouse_x_);
      const float counts_y = std::trunc(pad_mouse_y_);
      pad_mouse_x_ -= counts_x;
      pad_mouse_y_ -= counts_y;
      hardware->MoveMouse(static_cast<int>(counts_x), static_cast<int>(counts_y));
   }
}
