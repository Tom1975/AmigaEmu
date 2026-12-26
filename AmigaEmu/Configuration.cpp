#include "Configuration.h"

#include <SDL3/SDL.h>

#include "Settings.h"

namespace
{
   const char* PORT_INPUT_IDS[] = { "none", "mouse", "keys_a", "keys_b", "gamepad" };
   const char* ACTION_IDS[] = { "up", "down", "left", "right", "fire", "fire2" };
   const char* SET_IDS[] = { "joystick_keys_a", "joystick_keys_b" };
}

const AmigaModel Configuration::MODELS[] = {
   { "A500", "Amiga 500 (OCS, PAL, 68000)", true },
   { "A500+", "Amiga 500+ (ECS) - not emulated", false },
   { "A600", "Amiga 600 (ECS) - not emulated", false },
   { "A1200", "Amiga 1200 (AGA, 68020) - not emulated", false },
};
const int Configuration::MODEL_COUNT = sizeof(MODELS) / sizeof(MODELS[0]);

const unsigned int Configuration::SLOW_RAM_SIZES[] = { 0, 512, 1024, 1536 };
const int Configuration::SLOW_RAM_SIZE_COUNT = sizeof(SLOW_RAM_SIZES) / sizeof(SLOW_RAM_SIZES[0]);

const char* JoystickKeys::ActionName(int action)
{
   static const char* names[] = { "Up", "Down", "Left", "Right", "Fire", "Fire 2" };
   return (action >= 0 && action < ACTION_COUNT) ? names[action] : "";
}

const char* Configuration::PortInputName(PortInput input)
{
   switch (input)
   {
   case PortInput::NONE: return "Nothing";
   case PortInput::MOUSE: return "Mouse";
   case PortInput::KEYS_A: return "Joystick - keys A";
   case PortInput::KEYS_B: return "Joystick - keys B";
   case PortInput::GAMEPAD: return "Joystick - game controller";
   default: return "";
   }
}

// Set A : cursor keys, Right Ctrl, Right Alt. Set B : numeric keypad 8 / 2 / 4 / 6, 0, '.'
JoystickKeys Configuration::DefaultKeys(int set)
{
   JoystickKeys keys;
   if (set == 0)
   {
      keys.scancode[JoystickKeys::UP] = SDL_SCANCODE_UP;
      keys.scancode[JoystickKeys::DOWN] = SDL_SCANCODE_DOWN;
      keys.scancode[JoystickKeys::LEFT] = SDL_SCANCODE_LEFT;
      keys.scancode[JoystickKeys::RIGHT] = SDL_SCANCODE_RIGHT;
      keys.scancode[JoystickKeys::FIRE] = SDL_SCANCODE_RCTRL;
      keys.scancode[JoystickKeys::FIRE2] = SDL_SCANCODE_RALT;
   }
   else
   {
      keys.scancode[JoystickKeys::UP] = SDL_SCANCODE_KP_8;
      keys.scancode[JoystickKeys::DOWN] = SDL_SCANCODE_KP_2;
      keys.scancode[JoystickKeys::LEFT] = SDL_SCANCODE_KP_4;
      keys.scancode[JoystickKeys::RIGHT] = SDL_SCANCODE_KP_6;
      keys.scancode[JoystickKeys::FIRE] = SDL_SCANCODE_KP_0;
      keys.scancode[JoystickKeys::FIRE2] = SDL_SCANCODE_KP_PERIOD;
   }
   return keys;
}

Configuration::Configuration()
{
   keys[0] = DefaultKeys(0);
   keys[1] = DefaultKeys(1);
   SetDefaultPad();
}

void Configuration::SetDefaultPad()
{
   for (int button = 0; button < Gamepad::BIND_COUNT; button++)
      pad[button] = Gamepad::DefaultAction(button);
   stick_mouse_speed = 100;
}

void Configuration::Load(const Settings& settings)
{
   const Configuration defaults;

   model = settings.GetString("machine/model", defaults.model);
   bool known = false;
   for (int i = 0; i < MODEL_COUNT; i++)
      known |= (model == MODELS[i].id && MODELS[i].supported);
   if (!known)
      model = defaults.model;

   rom_path = settings.GetString("machine/rom", defaults.rom_path);
   const int slow = settings.GetInt("machine/slow_ram_kb", static_cast<int>(defaults.slow_ram_kb));
   slow_ram_kb = defaults.slow_ram_kb;
   for (int i = 0; i < SLOW_RAM_SIZE_COUNT; i++)
      if (slow == static_cast<int>(SLOW_RAM_SIZES[i]))
         slow_ram_kb = SLOW_RAM_SIZES[i];

   df1 = settings.GetInt("machine/df1", defaults.df1 ? 1 : 0) != 0;

   for (int p = 0; p < 2; p++)
   {
      const std::string id = settings.GetString("input/port" + std::to_string(p + 1), PORT_INPUT_IDS[static_cast<int>(defaults.port[p])]);
      port[p] = defaults.port[p];
      for (int i = 0; i < static_cast<int>(PortInput::COUNT); i++)
         if (id == PORT_INPUT_IDS[i])
            port[p] = static_cast<PortInput>(i);
   }

   drive_volume = settings.GetInt("sound/drive_volume", defaults.drive_volume);
   if (drive_volume < 0 || drive_volume > 100)
      drive_volume = defaults.drive_volume;

   for (int button = 0; button < Gamepad::BIND_COUNT; button++)
      if (!Gamepad::ActionFromId(settings.GetString(std::string("gamepad/") + Gamepad::ButtonId(button)), pad[button]))
         pad[button] = defaults.pad[button];
   stick_mouse_speed = settings.GetInt("gamepad/mouse_speed", defaults.stick_mouse_speed);
   if (stick_mouse_speed < 10 || stick_mouse_speed > 300)
      stick_mouse_speed = defaults.stick_mouse_speed;

   // Keys saved by name : independent from the SDL version
   for (int set = 0; set < 2; set++)
   {
      for (int a = 0; a < JoystickKeys::ACTION_COUNT; a++)
      {
         const std::string name = settings.GetString(std::string(SET_IDS[set]) + "/" + ACTION_IDS[a]);
         const SDL_Scancode code = name.empty() ? SDL_SCANCODE_UNKNOWN : SDL_GetScancodeFromName(name.c_str());
         keys[set].scancode[a] = (code != SDL_SCANCODE_UNKNOWN) ? code : defaults.keys[set].scancode[a];
      }
   }
}

void Configuration::Save(Settings& settings) const
{
   settings.SetString("machine/model", model);
   settings.SetString("machine/rom", rom_path);
   settings.SetInt("machine/slow_ram_kb", static_cast<int>(slow_ram_kb));
   settings.SetInt("machine/df1", df1 ? 1 : 0);
   settings.SetInt("sound/drive_volume", drive_volume);
   for (int p = 0; p < 2; p++)
      settings.SetString("input/port" + std::to_string(p + 1), PORT_INPUT_IDS[static_cast<int>(port[p])]);
   for (int button = 0; button < Gamepad::BIND_COUNT; button++)
      settings.SetString(std::string("gamepad/") + Gamepad::ButtonId(button), Gamepad::ActionId(pad[button]));
   settings.SetInt("gamepad/mouse_speed", stick_mouse_speed);
   for (int set = 0; set < 2; set++)
      for (int a = 0; a < JoystickKeys::ACTION_COUNT; a++)
         settings.SetString(std::string(SET_IDS[set]) + "/" + ACTION_IDS[a],
            SDL_GetScancodeName(static_cast<SDL_Scancode>(keys[set].scancode[a])));
}

bool Configuration::SameMachine(const Configuration& other) const
{
   return model == other.model && rom_path == other.rom_path && slow_ram_kb == other.slow_ram_kb && df1 == other.df1;
}
