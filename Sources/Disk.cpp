#include "Disk.h"
#include "StateArchive.h"

#include <filesystem>
#include <vector>

#define LOG(fmt, ...) if (logger_)logger_->Log(ILogger::Severity::SEV_DEBUG, fmt, ##__VA_ARGS__);

///////////////////////////////////////////////////////////
// Track
Track::Track():bitstream_(nullptr), size_(0)
{

}

Track::~Track()
{
   Clear();
}

void Track::Clear()
{
   delete[]bitstream_;
   bitstream_ = nullptr;
   size_ = 0;
}


///////////////////////////////////////////////////////////
// Side
Side::Side():nb_tracks_(0), track_(nullptr)
{

}

Side::~Side()
{
   Clear();
}

void Side::Clear()
{
   for (size_t i = 0; i < nb_tracks_; i++)
   {
      track_[i].Clear();
   }
   delete[]track_;
   track_ = nullptr;
   nb_tracks_ = 0;
}


///////////////////////////////////////////////////////////
// Disk
Disk::Disk() : valid_(false), logger_(nullptr)
{

}
Disk::Disk(std::string filepath, ILogger* logger): logger_(logger)
{
   valid_ = LoadFile(filepath);

}

Disk::~Disk()
{

}

void Disk::Init(ILogger* log)
{
   logger_ = log;
}


void Disk::ClearStructure()
{
   side_[0].Clear();
   side_[1].Clear();
}

bool Disk::LoadFile(std::string filepath)
{
   bool LoadOk = false;
   // todo : add various format support
   FILE *f;
   f = fopen(filepath.c_str(), "rb");
   if (f != nullptr)
   {
      fseek(f, 0, SEEK_END);
      const size_t size = ftell(f);
      rewind(f);

      auto* filebuffer = new unsigned char[size];
      if (fread(filebuffer, size, 1, f) == 1)
      {
         // Handle buffer
         LoadOk = LoadADF(filebuffer, size);
      }
      delete[] filebuffer;

      fclose(f);
   }

   return LoadOk;
}


int Disk::AddMFMByteToTrack(unsigned char* track, unsigned int index, unsigned short mfmbyte, int size,
   unsigned char previous_bit)
{
   if (track == nullptr)
      return index + (size );

   if (index > 0)
   {
      previous_bit = track[index - 1];
   }

   for (int i = 0; i < size; i++)
   {
      // Get bit
      unsigned char c = ((mfmbyte >> (size - 1 - i)) & 0x01);

      track[index++] = c;
      previous_bit = c;
   }
   return index;
}

int Disk::AddByteToTrack(unsigned char* track, unsigned int index, unsigned char byte, int size,
   unsigned char previous_bit)
{
   if (track == nullptr)
      return index + (size * 2);

   if (index > 0)
   {
      previous_bit = track[index - 1];
   }

   for (int i = 0; i < size; i++)
   {
      // Get bit
      unsigned char c = ((byte >> (7 - i)) & 0x01);

      if (c == 1)
      {
         track[index++] = 0;
         track[index] = 1;
      }
      else
      {
         track[index++] = (previous_bit == 0) ? 1 : 0;
         track[index] = 0;
      }

      previous_bit = track[index++];
   }
   return index;
}

int Disk::AddLongToTrackOddEven(unsigned char* track, unsigned int index, uint32_t *data, size_t nb_data)
{
   if (track == nullptr)
      return index + 64;

   unsigned char previous_bit = 0;
   if (index > 0)
   {
      previous_bit = track[index - 1];
   }

   for (int j = 0; j < 2; j++)
   {
      for (size_t k = 0; k < nb_data; k++)
      {
         for (int i = 0; i < 16; i++)
         {
            // Get bit
            unsigned char c = ((data[k] >> (31 - (i * 2) - j)) & 0x01);

            if (c == 1)
            {
               track[index++] = 0;
               track[index] = 1;
            }
            else
            {
               track[index++] = (previous_bit == 0) ? 1 : 0;
               track[index] = 0;
            }

            previous_bit = track[index++];
         }
      }
   }
   return index;
}

template<typename T> int Disk::AddOddEven(unsigned char* track, unsigned int index, T *data, size_t nb_data)
{
   if (track == nullptr)
      return index + sizeof(T)*2* nb_data;

   unsigned char previous_bit = 0;
   if (index > 0)
   {
      previous_bit = track[index - 1];
   }

   for (int j = 0; j < 2; j++)
   {
      for (size_t k = 0; k < nb_data; k++)
      {
         for (int i = 0; i < sizeof(T)*4; i++)
         {
            // Get bit
            unsigned char c = ((data[k] >> ((sizeof(T)*8-1) - (i * 2) - j)) & 0x01);

            if (c == 1)
            {
               track[index++] = 0;
               track[index] = 1;
            }
            else
            {
               track[index++] = (previous_bit == 0) ? 1 : 0;
               track[index] = 0;
            }

            previous_bit = track[index++];
         }
      }
   }
   return index;
}

size_t Disk::AddCylinderFromSectorList(Track* track, unsigned char track_number, size_t nb_sectors, size_t index, unsigned char* buffer_in, size_t buffer_size)
{
   track->size_ = Track::DEFAULT_SIZE;
   track->bitstream_ = new unsigned char[track->size_];

   // Fill track with GAP
   size_t default_count = 0;
   for (; default_count < track->size_ ; )
   {
      default_count = AddByteToTrack(track->bitstream_, default_count, 0xE5);
      //AddMFMByteToTrack(track->bitstream_, default_count, 0xE5E5);
   }

   if ((default_count & 0xF) > 0)
      AddMFMByteToTrack(track->bitstream_, default_count-16, 0xE5E5, default_count & 0xF);
   
 
   // add sectors
   int stream_index = 0;
   size_t stream_in = index;
   for (size_t s = 0; s < nb_sectors; s++)
   {
      // SYNC bits : 0xAAAAAAAA (0x2AAA first if the previous bit is a 1, to keep a valid MFM clock)
      const bool previous_one = (stream_index > 0 && track->bitstream_[stream_index - 1] != 0);
      stream_index = AddMFMByteToTrack(track->bitstream_, stream_index, previous_one ? 0x2AAA : 0xAAAA);
      stream_index = AddMFMByteToTrack(track->bitstream_, stream_index, 0xAAAA);
      // SYNC Word : 0x4489 0x4489
      stream_index = AddMFMByteToTrack(track->bitstream_, stream_index, 0x4489);
      stream_index = AddMFMByteToTrack(track->bitstream_, stream_index, 0x4489);

      // HEADER : 
      int stream_header = stream_index;
      uint32_t header_info = 0xFF000000 | (track_number << 16) | ((s & 0xFF) << 8) | ((nb_sectors - s) & 0xFF);
      stream_index = AddOddEven<uint32_t>(track->bitstream_, stream_index, &header_info, 1);

      // Label
      uint32_t label[] = { 0x0, 0x0 , 0x0 , 0x0 };
      stream_index = AddOddEven<uint32_t>(track->bitstream_, stream_index, label, 4);

      // Checksum
      uint32_t checksum = 0;

      for (size_t i = 0; i < 10; i++) 
      {
         uint32_t value = 0;
         for (int b = 0; b < 32; b++)
         {
            value <<= 1;
            value |= (track->bitstream_[stream_header + i * 32 + b])&0x01;
         }
         checksum ^= value;
      }
      checksum &= 0x55555555;
      stream_index = AddOddEven<uint32_t>(track->bitstream_, stream_index, &checksum, 1);

      // Data checksum
      size_t data_checksum_index = stream_index;
      checksum = 0;
      stream_index = AddOddEven<uint32_t>(track->bitstream_, stream_index, &checksum, 1);

      // Data
      stream_header = stream_index;
      stream_index = AddOddEven<unsigned char>(track->bitstream_, stream_index, &buffer_in[stream_in], 512);

      // Compute Data checksum
      checksum = 0;

      for (int i = 0; i < 256; i++) // 128*4*2 = 1024 = 512 bytes with MFM encoding
      {
         unsigned int value = 0;
         for (int b = 0; b < 32; b++)
         {
            value <<= 1;
            value |= (track->bitstream_[stream_header + i * 32 + b]) & 0x01;
         }
         checksum ^= value;
      }
      checksum &= 0x55555555;
      

      AddOddEven<uint32_t>(track->bitstream_, data_checksum_index, &checksum, 1);

      // Check clock bit of first data bit (depending on checksum !)
      /*if (track->bitstream_[stream_header + 1] == 1)
      {
         if (track->bitstream_[stream_header] != 1)
            track->bitstream_[stream_header] = 1;
      }
      else
      {
         if (track->bitstream_[stream_header-1] == 0)
         {
            if (track->bitstream_[stream_header] != 1)
               track->bitstream_[stream_header] = 1;
         }
         else
         {
            if (track->bitstream_[stream_header] != 0)
               track->bitstream_[stream_header] = 0;
         }
      }*/
         

      stream_in += 512;

   }

   return stream_index;
}



bool Disk::LoadADF(unsigned char* buffer, size_t size)
{
   // Load ADF :
   // - Check size
   size_t nb_sectors_total = size / 512;

   // - Size ok, load each track/side
   // todo : handle HD
   size_t nb_sectors = 11;
   size_t nb_tracks = nb_sectors_total / 11;
   nb_sides_ = (nb_tracks > 80) ? 2 : 1;
   size_t nb_cylinders;
   if (nb_sides_ == 1)
   {
      nb_cylinders = nb_tracks;
   }
   else
   {
      nb_cylinders = nb_tracks / 2;
   }

   // Nothing in the file, or a high density disk
   if (nb_cylinders == 0 || nb_cylinders > 84)
      return false;

   // Create structure.
   ClearStructure();

   for (size_t s = 0; s < nb_sides_; s++)
   {
      side_[s].nb_tracks_ = nb_cylinders;
      side_[s].track_ = new Track[nb_cylinders];
   }

   size_t index = 0;
   for (size_t c = 0; c < nb_cylinders; c++)
   {
      for (size_t s = 0; s < nb_sides_; s++)
      {
         LOG("DISK Side %i, cylinder %i, ", s, c);
         // The sectors always count 2 tracks per cylinder, the file only has the sides of the disk
         AddCylinderFromSectorList(&side_[s].track_[c], static_cast<unsigned char>(c*2+s), nb_sectors, index, buffer, size);
         index += nb_sectors * 512;

         /*char buffer[64] = {0};
         int cnt = 0;
         for (int i = 0; i < side_[s].track_[c].size_; i++)
         {
            char hex[4];
            sprintf(hex, "%2.2X ", side_[s].track_[c].bitstream_[cnt++]);
            strcat(buffer, hex);
            if ((cnt & 0xF) == 0)
            {
               LOG(buffer);
               buffer[0] = '\0';
            }
         }*/
      }
   }


   return true;
}

/////////////////////////////////////////////////////////////////////////////
// MFM tracks to ADF
namespace
{
   const size_t SECTORS = 11;
   const size_t SECTOR_SIZE = 512;

   uint32_t MfmLong(const Track& track, size_t pos)
   {
      uint32_t value = 0;
      for (size_t i = 0; i < 32; i++)
         value = (value << 1) | (track.bitstream_[(pos + i) % track.size_] & 1);
      return value;
   }

   // Odd bits first, then even bits
   uint32_t DecodedLong(const Track& track, size_t odd_pos, size_t even_pos)
   {
      return ((MfmLong(track, odd_pos) & 0x55555555) << 1) | (MfmLong(track, even_pos) & 0x55555555);
   }

   uint32_t MfmChecksum(const Track& track, size_t pos, size_t nb_longs)
   {
      uint32_t checksum = 0;
      for (size_t i = 0; i < nb_longs; i++)
         checksum ^= MfmLong(track, pos + i * 32);
      return checksum & 0x55555555;
   }
}

bool Disk::ReadSectors(const Track& track, unsigned int track_number, unsigned char* sectors)
{
   unsigned int found = 0;
   if (track.size_ == 0)
      return false;

   // The track is a loop : a sector can go over its end
   uint32_t shift = MfmLong(track, 0);
   for (size_t pos = 32; pos < track.size_ + 32; pos++)
   {
      if (shift == 0x44894489)
      {
         // Info, label (4 longs), header checksum, data checksum, data
         const uint32_t info = DecodedLong(track, pos, pos + 32);
         const unsigned int sector = (info >> 8) & 0xFF;
         const size_t data = pos + 14 * 32;
         if ((info >> 24) == 0xFF && ((info >> 16) & 0xFF) == track_number && sector < SECTORS
            && DecodedLong(track, pos + 10 * 32, pos + 11 * 32) == MfmChecksum(track, pos, 10)
            && DecodedLong(track, pos + 12 * 32, pos + 13 * 32) == MfmChecksum(track, data, 256))
         {
            for (size_t i = 0; i < SECTOR_SIZE / 4; i++)
            {
               const uint32_t value = DecodedLong(track, data + i * 32, data + (SECTOR_SIZE / 4 + i) * 32);
               for (size_t b = 0; b < 4; b++)
                  sectors[sector * SECTOR_SIZE + i * 4 + b] = static_cast<unsigned char>(value >> (24 - b * 8));
            }
            found |= 1u << sector;
         }
      }
      shift = (shift << 1) | (track.bitstream_[pos % track.size_] & 1);
   }
   return found == (1u << SECTORS) - 1;
}

bool Disk::SaveADF(std::vector<unsigned char>& adf, std::string& error)
{
   const size_t track_size = SECTORS * SECTOR_SIZE;
   std::vector<unsigned char> data(side_[0].nb_tracks_ * nb_sides_ * track_size);
   adf.clear();
   for (size_t c = 0; c < side_[0].nb_tracks_; c++)
   {
      for (size_t s = 0; s < nb_sides_; s++)
      {
         // Number in the sectors : 2 per cylinder, even for a single sided disk
         if (!ReadSectors(side_[s].track_[c], static_cast<unsigned int>(c * 2 + s), &data[(c * nb_sides_ + s) * track_size]))
         {
            error = "cylinder " + std::to_string(c) + ", side " + std::to_string(s) + " is not in the AmigaDOS format";
            return false;
         }
      }
   }
   adf.swap(data);
   return true;
}

bool Disk::SaveFile(const std::string& filepath, std::string& error)
{
   std::vector<unsigned char> adf;
   if (!SaveADF(adf, error))
      return false;

   const std::string temporary = filepath + ".tmp";
   FILE* f = fopen(temporary.c_str(), "wb");
   if (f == nullptr)
   {
      error = "cannot write " + temporary;
      return false;
   }
   bool ok = fwrite(adf.data(), adf.size(), 1, f) == 1;
   ok = (fclose(f) == 0) && ok;
   std::error_code code;
   if (ok)
      std::filesystem::rename(temporary, filepath, code);
   if (!ok || code)
   {
      error = "cannot write " + filepath;
      std::filesystem::remove(temporary, code);
      return false;
   }
   return true;
}

/////////////////////////////////////////////////////////////////////////////
// Snapshot. The bits take one byte each in memory, they are packed in the file
void Disk::SyncState(StateArchive& archive)
{
   archive.Tag(0x44534B30);      // DSK0
   archive.Sync(nb_sides_, valid_);
   for (Side& side : side_)
   {
      size_t nb_tracks = side.nb_tracks_;
      archive.Sync(nb_tracks);
      if (!archive.IsOk() || nb_tracks > 100)
      {
         archive.Fail();
         return;
      }
      if (!archive.IsSaving())
      {
         side.track_ = new Track[nb_tracks];
         side.nb_tracks_ = nb_tracks;
      }
      for (size_t t = 0; t < nb_tracks; t++)
      {
         Track& track = side.track_[t];
         size_t size = track.size_;
         archive.Sync(size);
         if (!archive.IsOk() || size > 1000000)
         {
            archive.Fail();
            return;
         }
         std::vector<unsigned char> packed((size + 7) / 8);
         for (size_t i = 0; archive.IsSaving() && i < size; i++)
            packed[i / 8] |= (track.bitstream_[i] & 1) << (7 - i % 8);
         archive.Bytes(packed.data(), packed.size());
         if (!archive.IsSaving())
         {
            track.bitstream_ = new unsigned char[size];
            track.size_ = size;
            for (size_t i = 0; i < size; i++)
               track.bitstream_[i] = (packed[i / 8] >> (7 - i % 8)) & 1;
         }
      }
   }
}
