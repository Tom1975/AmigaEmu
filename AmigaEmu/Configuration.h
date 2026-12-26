#pragma once

#include <string>

#include "Gamepad.h"

class Settings;

// What drives a controller port
enum class PortInput
{
   NONE,
   MOUSE,
   KEYS_A,        // Joystick from the keyboard, key set A
   KEYS_B,        // Joystick from the keyboard, key set B
   GAMEPAD,       // Joystick from the first game controller
   COUNT
};

// Keys of a joystick emulated with the keyboard (SDL scancodes)
struct JoystickKeys
{
   enum Action { UP, DOWN, LEFT, RIGHT, FIRE, FIRE2, ACTION_COUNT };
   int scancode[ACTION_COUNT];

   static const char* ActionName(int action);
};

// Machine emulated
struct AmigaModel
{
   const char* id;            // Saved in the configuration
   const char* label;
   bool supported;            // Emulated : the others are listed for later
};

// Everything the user chooses, saved in config/config.ini
struct Configuration
{
   // Machine : changing it powers the Amiga off and on
   std::string model = "A500";
   std::string rom_path = "Kickstart 1.2.rom";
   unsigned int slow_ram_kb = 512;      // A501 trapdoor expansion
   bool df1 = false;                    // External disk drive

   // Controller ports : [0] = port 1, [1] = port 2
   PortInput port[2] = { PortInput::MOUSE, PortInput::KEYS_A };
   JoystickKeys keys[2];                // Key sets A and B

   // Game controller : what each button does (see Gamepad::Action), speed of the mouse driven by the right stick in %
   int pad[Gamepad::BIND_COUNT];
   int stick_mouse_speed = 100;

   // Noises of the disk drive, in %. 0 : off
   int drive_volume = 50;

   Configuration();

   void Load(const Settings& settings);
   void Save(Settings& settings) const;

   // Same machine : no need to power it off and on
   bool SameMachine(const Configuration& other) const;
   static JoystickKeys DefaultKeys(int set);
   void SetDefaultPad();

   static const AmigaModel MODELS[];
   static const int MODEL_COUNT;
   static const unsigned int SLOW_RAM_SIZES[];
   static const int SLOW_RAM_SIZE_COUNT;
   static const char* PortInputName(PortInput input);
};
