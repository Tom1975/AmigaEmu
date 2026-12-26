#pragma once

#include <functional>
#include <string>
#include <vector>

// File chooser drawn by the emulator : needs nothing from the system (portal, zenity...), works in gamescope
// and with a game controller
class FileBrowser
{
public:
   // extension : files listed ("adf"), added to the name of a saved file. start : file or folder shown first (may be empty)
   void Open(const std::string& title, const std::string& extension, const std::string& start, bool save,
      std::function<void(const std::string&)> result);
   bool IsOpen() const { return open_; }
   void Draw();

private:
   struct Entry
   {
      std::string name;
      bool folder;
   };

   // Reads a folder. The current one is kept if it cannot be read
   bool ReadFolder(const std::string& folder);
   void Choose(const std::string& name);

   bool open_ = false;
   bool save_ = false;
   bool all_files_ = false;
   bool focus_list_ = false;           // Folder just opened : its first line takes the focus
   std::string title_;
   std::string extension_;
   std::string folder_;
   std::string folder_edit_;
   std::string name_;                  // File to save
   std::string overwrite_;             // Existing file : saved if chosen again
   std::string error_;
   std::vector<Entry> entries_;
   std::function<void(const std::string&)> result_;
};
