#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <type_traits>
#include <vector>

// State of the machine, written to or read from a buffer by the same code : each chip has a SyncState() method that
// gives its members, so what is saved and what is restored cannot differ.
// Every number takes 8 bytes, big endian : the same file on every compiler.
class StateArchive
{
public:
   // To change when the content of a SyncState() method changes. What is new is read only if GetVersion() has it
   // 2 : Denise, colors written but not shown yet
   // 3 : Denise, collisions
   static const uint32_t VERSION = 3;

   StateArchive() : saving_(true), ok_(true), version_(VERSION), position_(0) {}
   StateArchive(std::vector<unsigned char> data, uint32_t version)
      : saving_(false), ok_(true), version_(version), data_(std::move(data)), position_(0) {}

   uint32_t GetVersion() const { return version_; }

   bool IsSaving() const { return saving_; }
   // false : the data is too short, or is not what is expected
   bool IsOk() const { return ok_; }
   bool IsEnd() const { return position_ == data_.size(); }
   void Fail() { ok_ = false; }
   const std::vector<unsigned char>& GetData() const { return data_; }

   template<typename... T> void Sync(T&... values) { (SyncOne(values), ...); }

   void Bytes(unsigned char* bytes, size_t size)
   {
      if (saving_)
      {
         data_.insert(data_.end(), bytes, bytes + size);
         return;
      }
      if (!ok_ || size > data_.size() - position_)
      {
         ok_ = false;
         return;
      }
      memcpy(bytes, &data_[position_], size);
      position_ += size;
   }

   // Start of a part : finds the errors early
   void Tag(uint32_t tag)
   {
      uint32_t value = tag;
      SyncOne(value);
      if (value != tag)
         ok_ = false;
   }

private:
   template<typename T, size_t N> void SyncOne(T(&values)[N])
   {
      for (T& value : values)
         SyncOne(value);
   }
   template<typename T> void SyncOne(T& value)
   {
      static_assert(std::is_integral<T>::value || std::is_enum<T>::value, "Numbers only");
      unsigned char bytes[8];
      if (saving_)
      {
         const uint64_t number = static_cast<uint64_t>(value);
         for (int i = 0; i < 8; i++)
            bytes[i] = static_cast<unsigned char>(number >> (56 - 8 * i));
         Bytes(bytes, sizeof(bytes));
         return;
      }
      Bytes(bytes, sizeof(bytes));
      if (!ok_)
         return;
      uint64_t number = 0;
      for (int i = 0; i < 8; i++)
         number = (number << 8) | bytes[i];
      value = static_cast<T>(number);
   }

   bool saving_;
   bool ok_;
   uint32_t version_;
   std::vector<unsigned char> data_;
   size_t position_;
};
