#pragma once

#include <string>
#include <vector>

// What a Kickstart image is : size, version, checksum
struct RomInfo
{
   bool valid = false;           // Can be loaded : 256 or 512 KB, not encrypted
   std::string error;            // Why it cannot be loaded
   size_t size = 0;
   unsigned int version = 0;     // exec version.revision, e.g. 33.180 for Kickstart 1.2
   unsigned int revision = 0;
   bool checksum_ok = false;     // Sum of the longs with end-around carry = $FFFFFFFF
   bool doubled = false;         // 512 KB file made of a 256 KB ROM twice

   // "Kickstart 1.2 (33.180), 256 KB"
   std::string Description() const;
   // Kickstart name of a version : "1.2", "1.3", "2.04"... Empty if unknown
   static std::string KickstartName(unsigned int version, unsigned int revision);

   static RomInfo FromData(const std::vector<unsigned char>& data);
   static RomInfo FromFile(const std::string& path);
   // Reads the image : data is 512 KB, a 256 KB ROM is mirrored
   static RomInfo Load(const std::string& path, std::vector<unsigned char>& data);
};
