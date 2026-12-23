#include "Settings.h"

#include <cstdlib>
#include <fstream>
#include <SDL3/SDL.h>

namespace
{
   std::string Trim(const std::string& str)
   {
      const size_t begin = str.find_first_not_of(" \t\r\n");
      if (begin == std::string::npos)
         return "";
      const size_t end = str.find_last_not_of(" \t\r\n");
      return str.substr(begin, end - begin + 1);
   }

   // QSettings quotes the values with special characters
   std::string Unquote(const std::string& str)
   {
      if (str.size() < 2 || str.front() != '"' || str.back() != '"')
         return str;
      std::string out;
      for (size_t i = 1; i + 1 < str.size(); i++)
      {
         if (str[i] == '\\' && i + 2 < str.size())
            i++;
         out += str[i];
      }
      return out;
   }

   std::string Quote(const std::string& str)
   {
      if (str.find_first_of(";,=\"\\#") == std::string::npos && Trim(str) == str)
         return str;
      std::string out = "\"";
      for (char c : str)
      {
         if (c == '"' || c == '\\')
            out += '\\';
         out += c;
      }
      return out + "\"";
   }
}

Settings::Settings(const std::string& path) : path_(path)
{
}

void Settings::Split(const std::string& key, std::string& section, std::string& name)
{
   const size_t pos = key.find('/');
   if (pos == std::string::npos)
   {
      // QSettings puts the keys without section in [General]
      section = "General";
      name = key;
   }
   else
   {
      section = key.substr(0, pos);
      name = key.substr(pos + 1);
   }
}

bool Settings::Load()
{
   std::ifstream file(path_);
   if (!file)
      return false;

   std::string line, section = "General";
   while (std::getline(file, line))
   {
      line = Trim(line);
      if (line.empty() || line[0] == ';' || line[0] == '#')
         continue;
      if (line.front() == '[' && line.back() == ']')
      {
         section = line.substr(1, line.size() - 2);
         continue;
      }
      const size_t pos = line.find('=');
      if (pos == std::string::npos)
         continue;
      values_[section][Trim(line.substr(0, pos))] = Unquote(Trim(line.substr(pos + 1)));
   }
   return true;
}

bool Settings::Save() const
{
   // Create the folder if needed
   const size_t pos = path_.find_last_of("/\\");
   if (pos != std::string::npos)
      SDL_CreateDirectory(path_.substr(0, pos).c_str());

   std::ofstream file(path_);
   if (!file)
      return false;
   for (auto& section : values_)
   {
      file << "[" << section.first << "]\n";
      for (auto& value : section.second)
         file << value.first << "=" << Quote(value.second) << "\n";
      file << "\n";
   }
   return true;
}

std::string Settings::GetString(const std::string& key, const std::string& default_value) const
{
   std::string section, name;
   Split(key, section, name);
   auto it = values_.find(section);
   if (it == values_.end())
      return default_value;
   auto value = it->second.find(name);
   return value == it->second.end() ? default_value : value->second;
}

int Settings::GetInt(const std::string& key, int default_value) const
{
   const std::string value = GetString(key);
   if (value.empty())
      return default_value;
   char* end = nullptr;
   const long result = strtol(value.c_str(), &end, 10);
   return (*end == '\0') ? static_cast<int>(result) : default_value;
}

void Settings::SetString(const std::string& key, const std::string& value)
{
   std::string section, name;
   Split(key, section, name);
   values_[section][name] = value;
}

void Settings::SetInt(const std::string& key, int value)
{
   SetString(key, std::to_string(value));
}

void Settings::Remove(const std::string& key)
{
   std::string section, name;
   Split(key, section, name);
   auto it = values_.find(section);
   if (it != values_.end())
      it->second.erase(name);
}
