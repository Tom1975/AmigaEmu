#pragma once

#include <map>
#include <string>

// Minimal INI file, compatible with the files written by QSettings (IniFormat).
// Keys are given as "section/key".
class Settings
{
public:
   explicit Settings(const std::string& path);

   bool Load();
   bool Save() const;

   std::string GetString(const std::string& key, const std::string& default_value = "") const;
   int GetInt(const std::string& key, int default_value = 0) const;
   void SetString(const std::string& key, const std::string& value);
   void SetInt(const std::string& key, int value);
   void Remove(const std::string& key);

private:
   std::string path_;
   // section -> (key -> value)
   std::map<std::string, std::map<std::string, std::string>> values_;

   static void Split(const std::string& key, std::string& section, std::string& name);
};
