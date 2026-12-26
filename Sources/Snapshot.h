#pragma once

#include <string>
#include <vector>

class Motherboard;

// Snapshot of the whole machine, in the container of the UAE state files (.uss, "ASF" format) : hunks with a name
// of 4 letters, a size (header included) and flags, big endian, padded to 4 bytes.
//
//   ASF   version, emulator, comment
//   CPU   68000 registers              \  as described by the format
//   CRAM  chip RAM                      |
//   BRAM  slow RAM, if any              |
//   ROM   Kickstart : version and CRC  /  (never its content)
//   AEMU  ours : complete state of every chip, in the middle of what it does, and the disk with what was written
//         on it. The machine restored behaves exactly as the one saved
//   END
//
// Only the files with an AEMU hunk can be loaded : the states of the other emulators are refused.
class Snapshot
{
public:
   // The machine first runs to the end of the current instruction of the CPU
   static bool Save(Motherboard& motherboard, std::vector<unsigned char>& file, std::string& error);
   // Nothing is changed in the machine if it fails
   static bool Load(Motherboard& motherboard, const std::vector<unsigned char>& file, std::string& error);

   static bool SaveFile(Motherboard& motherboard, const std::string& path, std::string& error);
   static bool LoadFile(Motherboard& motherboard, const std::string& path, std::string& error);
};
