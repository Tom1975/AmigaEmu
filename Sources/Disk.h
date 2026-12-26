#pragma once
class StateArchive;
#include <string>
#include <vector>
#include <cstdint>

#include "ILogger.h"
class Track
{
public:
   Track();
   virtual ~Track();

   void Clear();

   // MFM bits of a turn, 2 us each
   static constexpr size_t DEFAULT_SIZE = 0x19000;

   unsigned char* bitstream_;
   size_t size_;
};

class Side
{
public:
   Side();
   virtual ~Side();

   void Clear();


   Track *track_;
   size_t nb_tracks_;

};

class Disk
{
public:
   Disk();
   Disk(std::string filepath, ILogger* logger = nullptr);
   virtual ~Disk();

   // Snapshot : gives every member
   void SyncState(StateArchive& archive);

   void Init(ILogger* log);
   bool LoadFile(std::string filepath);
   bool LoadADF(unsigned char* buffer, size_t size);
   // Sectors of every track, decoded as trackdisk.device does. False if one cannot be read (disk not in the AmigaDOS
   // format) : an ADF file cannot hold it
   bool SaveADF(std::vector<unsigned char>& adf, std::string& error);
   // The previous file is replaced only once the new one is complete
   bool SaveFile(const std::string& filepath, std::string& error);
   bool IsValid() { return valid_; }

   Side side_[2];
   size_t nb_sides_;

private:
   void ClearStructure();
   size_t AddCylinderFromSectorList(Track* track, unsigned char track_number, size_t nb_sectors, size_t index, unsigned char* buffer_in, size_t buffer_size);
   int AddMFMByteToTrack(unsigned char* track, unsigned int index, unsigned short mfmbyte, int size = 16, unsigned char previous_bit = 0);
   int AddByteToTrack(unsigned char* track, unsigned int index, unsigned char byte, int size = 8, unsigned char previous_bit = 0);
   bool ReadSectors(const Track& track, unsigned int track_number, unsigned char* sectors);
   int AddLongToTrackOddEven(unsigned char* track, unsigned int index, uint32_t *data, size_t nb_data);
   template<typename T> int AddOddEven(unsigned char* track, unsigned int index, T *data, size_t nb_data);
   bool valid_;

   ILogger* logger_;
};
