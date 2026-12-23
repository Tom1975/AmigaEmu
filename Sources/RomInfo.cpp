#include "RomInfo.h"

#include <cstdio>
#include <cstring>

namespace
{
   const size_t KB = 1024;

   bool ReadFile(const std::string& path, std::vector<unsigned char>& data)
   {
      FILE* f = fopen(path.c_str(), "rb");
      if (f == nullptr)
         return false;
      data.clear();
      unsigned char buffer[64 * 1024];
      size_t read;
      // Bigger than any ROM : no need to read more
      while ((read = fread(buffer, 1, sizeof(buffer), f)) > 0 && data.size() <= 1024 * KB)
         data.insert(data.end(), buffer, buffer + read);
      fclose(f);
      return true;
   }
}

std::string RomInfo::KickstartName(unsigned int version, unsigned int revision)
{
   switch (version)
   {
   case 30: return "1.0";
   case 31: return "1.1 (NTSC)";
   case 32: return "1.1 (PAL)";
   case 33: return "1.2";
   case 34: return "1.3";
   case 35: return "1.3 (A2024)";
   case 36: return "2.0";
   case 37: return revision >= 350 ? "2.05" : "2.04";
   case 39: return "3.0";
   case 40: return "3.1";
   default: return "";
   }
}

std::string RomInfo::Description() const
{
   if (!valid)
      return error;
   char text[128];
   const std::string name = KickstartName(version, revision);
   snprintf(text, sizeof(text), "Kickstart %s (%u.%u), %u KB%s%s", name.empty() ? "?" : name.c_str(), version, revision,
      static_cast<unsigned int>((doubled ? size / 2 : size) / KB), doubled ? " (image doubled)" : "", checksum_ok ? "" : ", bad checksum");
   return text;
}

RomInfo RomInfo::FromData(const std::vector<unsigned char>& data)
{
   RomInfo info;
   info.size = data.size();
   if (data.size() >= 11 && memcmp(data.data(), "AMIROMTYPE1", 11) == 0)
   {
      info.error = "Encrypted ROM (Amiga Forever) : not supported";
      return info;
   }
   if (data.size() != 256 * KB && data.size() != 512 * KB)
   {
      info.error = "Not a Kickstart : " + std::to_string(data.size() / KB) + " KB (256 or 512 expected)";
      return info;
   }
   info.valid = true;
   info.version = (data[12] << 8) | data[13];
   info.revision = (data[14] << 8) | data[15];

   unsigned long long sum = 0;
   for (size_t i = 0; i < data.size(); i += 4)
   {
      sum += (static_cast<unsigned int>(data[i]) << 24) | (data[i + 1] << 16) | (data[i + 2] << 8) | data[i + 3];
      if (sum > 0xFFFFFFFFull)
         sum = (sum & 0xFFFFFFFFull) + 1;
   }
   info.checksum_ok = (sum == 0xFFFFFFFFull);
   info.doubled = data.size() == 512 * KB && memcmp(data.data(), data.data() + 256 * KB, 256 * KB) == 0;
   return info;
}

RomInfo RomInfo::FromFile(const std::string& path)
{
   std::vector<unsigned char> data;
   if (!ReadFile(path, data))
   {
      RomInfo info;
      info.error = "Cannot open " + path;
      return info;
   }
   return FromData(data);
}

RomInfo RomInfo::Load(const std::string& path, std::vector<unsigned char>& data)
{
   RomInfo info;
   if (!ReadFile(path, data))
   {
      info.error = "Cannot open " + path;
      return info;
   }
   info = FromData(data);
   if (info.valid && data.size() == 256 * KB)
      data.insert(data.end(), data.begin(), data.end());
   return info;
}
