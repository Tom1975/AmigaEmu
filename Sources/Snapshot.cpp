#include "Snapshot.h"

#include <cstdint>
#include <cstdio>
#include <map>

#include "Motherboard.h"
#include "StateArchive.h"

namespace
{
   // To change when the content of a SyncState() method changes
   const uint32_t STATE_VERSION = 1;

   const uint32_t CHIP_RAM_SIZE = 512 * 1024;
   const uint32_t ROM_BASE = 0xF80000;
   const uint32_t ROM_SIZE = 512 * 1024;

   typedef std::vector<unsigned char> Buffer;

   void Put(Buffer& out, uint32_t value, int size = 4)
   {
      for (int i = size - 1; i >= 0; i--)
         out.push_back(static_cast<unsigned char>(value >> (8 * i)));
   }

   void PutString(Buffer& out, const std::string& text)
   {
      out.insert(out.end(), text.begin(), text.end());
      out.push_back(0);
   }

   uint32_t Get(const Buffer& in, size_t offset)
   {
      if (offset + 4 > in.size())
         return 0;
      return (static_cast<uint32_t>(in[offset]) << 24) | (in[offset + 1] << 16) | (in[offset + 2] << 8) | in[offset + 3];
   }

   void PutHunk(Buffer& file, const char* name, const Buffer& content)
   {
      file.insert(file.end(), name, name + 4);
      Put(file, static_cast<uint32_t>(content.size() + 12));
      Put(file, 0);
      file.insert(file.end(), content.begin(), content.end());
      while (file.size() % 4 != 0)
         file.push_back(0);
   }

   uint32_t Crc32(const unsigned char* data, size_t size)
   {
      uint32_t table[256];
      for (uint32_t i = 0; i < 256; i++)
      {
         uint32_t c = i;
         for (int bit = 0; bit < 8; bit++)
            c = (c & 1) ? 0xEDB88320 ^ (c >> 1) : c >> 1;
         table[i] = c;
      }
      uint32_t crc = 0xFFFFFFFF;
      for (size_t i = 0; i < size; i++)
         crc = table[(crc ^ data[i]) & 0xFF] ^ (crc >> 8);
      return ~crc;
   }

   Buffer Ram(uint32_t address, const unsigned char* data, uint32_t size)
   {
      Buffer hunk;
      Put(hunk, address);
      Put(hunk, size);
      Put(hunk, 0);           // Not compressed
      hunk.insert(hunk.end(), data, data + size);
      return hunk;
   }

   // Memory of a RAM hunk
   bool CheckRam(const Buffer& hunk, uint32_t address, uint32_t max_size)
   {
      return hunk.size() >= 12 && Get(hunk, 0) == address && Get(hunk, 4) <= max_size && Get(hunk, 8) == 0
         && hunk.size() - 12 >= Get(hunk, 4);
   }
}

bool Snapshot::Save(Motherboard& motherboard, std::vector<unsigned char>& file, std::string& error)
{
   if (!motherboard.RunToSnapshotPoint())
   {
      error = "The CPU does not reach the end of an instruction";
      return false;
   }

   StateArchive state;
   motherboard.SyncState(state);

   file.clear();
   Buffer hunk;
   Put(hunk, 1);
   PutString(hunk, "AmigaEmu");
   PutString(hunk, "1");
   PutString(hunk, "");
   PutHunk(file, "ASF ", hunk);

   M68k* cpu = motherboard.GetCpu();
   unsigned short irc, ird, ir;
   cpu->GetIR(irc, ird, ir);
   hunk.clear();
   Put(hunk, 68000);
   Put(hunk, 0);
   for (unsigned char i = 0; i < 8; i++)
      Put(hunk, cpu->GetDataRegister(i));
   for (unsigned char i = 0; i < 7; i++)
      Put(hunk, cpu->GetAddressRegister(i));
   Put(hunk, cpu->GetInstructionAddress());
   Put(hunk, 0);
   Put(hunk, irc, 2);
   Put(hunk, ird, 2);
   Put(hunk, cpu->GetDataUsp());
   Put(hunk, cpu->GetDataSsp());
   Put(hunk, cpu->GetSr(), 2);
   Put(hunk, 0);
   PutHunk(file, "CPU ", hunk);

   Bus* bus = motherboard.GetBus();
   PutHunk(file, "CRAM", Ram(0, bus->GetRam(), CHIP_RAM_SIZE));
   if (bus->GetSlowRamSize() > 0)
      PutHunk(file, "BRAM", Ram(Bus::SLOW_RAM_BASE, bus->GetSlowRam(), bus->GetSlowRamSize()));

   const unsigned char* rom = motherboard.GetRom();
   hunk.clear();
   Put(hunk, ROM_BASE);
   Put(hunk, ROM_SIZE);
   Put(hunk, 0);
   Put(hunk, 0);
   hunk.insert(hunk.end(), rom + 12, rom + 16);
   Put(hunk, Crc32(rom, ROM_SIZE));
   PutString(hunk, "Kickstart");
   PutString(hunk, "");
   PutHunk(file, "ROM ", hunk);

   hunk.clear();
   Put(hunk, STATE_VERSION);
   Put(hunk, static_cast<uint32_t>(state.GetData().size()));
   Put(hunk, Crc32(state.GetData().data(), state.GetData().size()));
   hunk.insert(hunk.end(), state.GetData().begin(), state.GetData().end());
   PutHunk(file, "AEMU", hunk);
   PutHunk(file, "END ", Buffer());
   return true;
}

bool Snapshot::Load(Motherboard& motherboard, const std::vector<unsigned char>& file, std::string& error)
{
   // Everything is checked before the machine is touched
   if (file.size() < 12 || memcmp(file.data(), "ASF ", 4) != 0)
   {
      error = "Not a snapshot";
      return false;
   }
   std::map<std::string, Buffer> hunks;
   size_t position = 0;
   bool end = false;
   while (!end)
   {
      const uint32_t size = Get(file, position + 4);
      if (file.size() - position < 12 || size < 12 || size > file.size() - position)
      {
         error = "The file is truncated";
         return false;
      }
      const std::string name(file.begin() + position, file.begin() + position + 4);
      hunks[name].assign(file.begin() + position + 12, file.begin() + position + size);
      end = (name == "END ");
      position += (size + 3) & ~3u;
      if (!end && position >= file.size())
      {
         error = "The file is truncated";
         return false;
      }
   }

   const Buffer& data = hunks["AEMU"];
   if (data.empty())
   {
      error = "Snapshot of another emulator : not supported";
      return false;
   }
   if (Get(data, 0) != STATE_VERSION)
   {
      error = "Snapshot of another version of AmigaEmu";
      return false;
   }
   const uint32_t state_size = Get(data, 4);
   const Buffer& chip = hunks["CRAM"];
   const Buffer& slow = hunks["BRAM"];
   const Buffer& rom = hunks["ROM "];
   if (data.size() < 12 || state_size > data.size() - 12 || Crc32(data.data() + 12, state_size) != Get(data, 8)
      || !CheckRam(chip, 0, CHIP_RAM_SIZE) || Get(chip, 4) != CHIP_RAM_SIZE
      || (!slow.empty() && !CheckRam(slow, Bus::SLOW_RAM_BASE, Bus::SLOW_RAM_MAX)) || rom.size() < 24)
   {
      error = "The file is damaged";
      return false;
   }
   if (Get(rom, 20) != Crc32(motherboard.GetRom(), ROM_SIZE))
   {
      error = "Made with another Kickstart (version " + std::to_string(Get(rom, 16) >> 16) + "." + std::to_string(Get(rom, 16) & 0xFFFF)
         + ") : choose it in the configuration first";
      return false;
   }

   Bus* bus = motherboard.GetBus();
   memcpy(bus->GetRam(), &chip[12], CHIP_RAM_SIZE);
   const uint32_t slow_size = slow.empty() ? 0 : Get(slow, 4);
   bus->SetSlowRamSize(slow_size);
   if (slow_size > 0)
      memcpy(bus->GetSlowRam(), &slow[12], slow_size);

   StateArchive state(Buffer(data.begin() + 12, data.begin() + 12 + state_size));
   motherboard.SyncState(state);
   if (!state.IsOk() || !state.IsEnd())
   {
      // Good checksum : only a mistake in STATE_VERSION gets here
      motherboard.PowerOn();
      error = "The content is not the expected one : the Amiga was reset";
      return false;
   }
   motherboard.FinishTick();
   return true;
}

bool Snapshot::SaveFile(Motherboard& motherboard, const std::string& path, std::string& error)
{
   std::vector<unsigned char> file;
   if (!Save(motherboard, file, error))
      return false;
   FILE* f = fopen(path.c_str(), "wb");
   bool ok = f != nullptr && fwrite(file.data(), 1, file.size(), f) == file.size();
   if (f != nullptr)
      ok = (fclose(f) == 0) && ok;
   if (!ok)
      error = "Cannot write " + path;
   return ok;
}

bool Snapshot::LoadFile(Motherboard& motherboard, const std::string& path, std::string& error)
{
   FILE* f = fopen(path.c_str(), "rb");
   if (f == nullptr)
   {
      error = "Cannot open " + path;
      return false;
   }
   std::vector<unsigned char> file;
   unsigned char buffer[65536];
   size_t count;
   while ((count = fread(buffer, 1, sizeof(buffer), f)) > 0)
      file.insert(file.end(), buffer, buffer + count);
   fclose(f);
   return Load(motherboard, file, error);
}
