#include "FileBrowser.h"

#include <algorithm>
#include <filesystem>
#include <SDL3/SDL.h>

#include "imgui.h"
#include "imgui_stdlib.h"
#include "Gamepad.h"

namespace fs = std::filesystem;

namespace
{
   bool HasExtension(const std::string& name, const std::string& extension)
   {
      const std::string end = "." + extension;
      return name.size() > end.size() && SDL_strcasecmp(name.c_str() + name.size() - end.size(), end.c_str()) == 0;
   }
}

void FileBrowser::Open(const std::string& title, const std::string& extension, const std::string& start, bool save,
   std::function<void(const std::string&)> result)
{
   title_ = title;
   extension_ = extension;
   save_ = save;
   result_ = std::move(result);
   all_files_ = false;
   name_.clear();
   overwrite_.clear();
   open_ = true;

   // Last folder used, or the one of the user
   std::error_code error;
   const fs::path path = start.empty() ? fs::path() : fs::absolute(fs::u8path(start), error);
   const fs::path folder = fs::is_directory(path, error) ? path : path.parent_path();
   if (save && folder != path)
      name_ = path.filename().u8string();
   focus_save_ = !name_.empty();
   if (!folder.empty() && ReadFolder(folder.u8string()))
      return;
   // In a snap, HOME is the private folder of the package : the disks are in the real one
   const char* home = SDL_getenv("SNAP_REAL_HOME");
   if (home == nullptr)
      home = SDL_GetUserFolder(SDL_FOLDER_HOME);
   if (home == nullptr || !ReadFolder(home))
      ReadFolder(fs::current_path(error).u8string());
   error_.clear();
}

bool FileBrowser::ReadFolder(const std::string& folder)
{
   std::error_code error;
   fs::path path = fs::absolute(fs::u8path(folder), error).lexically_normal();
   if (!path.has_filename() && path.has_relative_path())
      path = path.parent_path();       // "folder/" : its parent would be itself
   std::vector<Entry> entries;
   fs::directory_iterator it(path, error);
   for (; !error && it != fs::directory_iterator(); it.increment(error))
   {
      std::error_code ignored;
      const std::string name = it->path().filename().u8string();
      const bool is_folder = it->is_directory(ignored);
      if (name[0] != '.' && (is_folder || all_files_ || HasExtension(name, extension_)))
         entries.push_back({ name, is_folder });
   }
   if (error)
   {
      error_ = "Cannot open " + folder + " : " + error.message();
      return false;
   }
   std::sort(entries.begin(), entries.end(), [](const Entry& a, const Entry& b)
   {
      if (a.folder != b.folder)
         return a.folder;
      const int order = SDL_strcasecmp(a.name.c_str(), b.name.c_str());
      return order != 0 ? order < 0 : a.name < b.name;
   });
   entries_ = std::move(entries);
   folder_ = folder_edit_ = path.u8string();
   error_.clear();
   focus_list_ = true;
   return true;
}

void FileBrowser::Choose(const std::string& name)
{
   std::string file = name;
   if (save_ && !HasExtension(file, extension_))
      file += "." + extension_;
   const std::string path = (fs::u8path(folder_) / fs::u8path(file)).u8string();
   std::error_code ignored;
   if (save_ && fs::exists(fs::u8path(path), ignored) && overwrite_ != path)
   {
      overwrite_ = path;
      error_ = file + " already exists : Save again to replace it";
      return;
   }
   open_ = false;
   result_(path);
}

void FileBrowser::Draw()
{
   if (!open_)
      return;

   const ImGuiViewport* viewport = ImGui::GetMainViewport();
   const float unit = ImGui::GetFontSize();
   ImGui::SetNextWindowPos(viewport->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
   ImGui::SetNextWindowSize(ImVec2(std::min(unit * 45, viewport->WorkSize.x * 0.9f), std::min(unit * 32, viewport->WorkSize.y * 0.9f)),
      ImGuiCond_Appearing);
   const bool visible = ImGui::Begin((title_ + "###file_browser").c_str(), &open_,
      ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoDocking);
   if (visible)
   {
      if (ImGui::IsWindowAppearing())
         ImGui::SetWindowFocus();

      // Folder : can be typed (other drive, network...)
      ImGui::SetNextItemWidth(-1);
      if (ImGui::InputText("##folder", &folder_edit_, ImGuiInputTextFlags_EnterReturnsTrue))
         ReadFolder(folder_edit_);

      const float bottom = ImGui::GetFrameHeightWithSpacing() * (save_ ? 2 : 1) + ImGui::GetTextLineHeightWithSpacing();
      std::string enter, chosen;
      ImGui::BeginChild("files", ImVec2(0, -bottom), ImGuiChildFlags_Borders | ImGuiChildFlags_NavFlattened);
      if (focus_list_)
      {
         ImGui::SetScrollY(0);
         if (!focus_save_)
            ImGui::SetKeyboardFocusHere();
         focus_list_ = false;
      }
      if (ImGui::Selectable("[..]"))
         enter = fs::u8path(folder_).parent_path().u8string();
      for (size_t i = 0; i < entries_.size(); i++)
      {
         const Entry& entry = entries_[i];
         ImGui::PushID(static_cast<int>(i));
         const std::string label = entry.folder ? "[" + entry.name + "]" : entry.name;
         // The name is an ID too : without "##", it is shown as it is
         if (ImGui::Selectable("##entry"))
            (entry.folder ? enter : chosen) = entry.folder ? (fs::u8path(folder_) / fs::u8path(entry.name)).u8string() : entry.name;
         ImGui::SameLine(0, 0);
         ImGui::TextUnformatted(label.c_str());
         ImGui::PopID();
      }
      if (entries_.empty())
         ImGui::TextDisabled("No .%s file here", extension_.c_str());
      ImGui::EndChild();

      if (!error_.empty())
         ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "%s", error_.c_str());
      else
         ImGui::NewLine();

      bool save = false;
      if (save_)
      {
         ImGui::SetNextItemWidth(-1);
         save = ImGui::InputTextWithHint("##name", "Name of the file", &name_, ImGuiInputTextFlags_EnterReturnsTrue);
         ImGui::BeginDisabled(name_.empty());
         if (focus_save_)
            ImGui::SetKeyboardFocusHere();
         focus_save_ = false;
         save |= ImGui::Button("Save");
         ImGui::EndDisabled();
         ImGui::SameLine();
      }
      if (ImGui::Button("Cancel"))
         open_ = false;
      ImGui::SameLine();
      if (ImGui::Checkbox("All files", &all_files_))
         ReadFolder(folder_);

      static const Gamepad::Hint HINTS[] = { { Gamepad::A, "Select" }, { Gamepad::B, "Cancel" } };
      if (ImGui::GetIO().ConfigFlags & ImGuiConfigFlags_NavEnableGamepad)
      {
         ImGui::SameLine(0, unit * 2);
         Gamepad::Hints(HINTS, IM_ARRAYSIZE(HINTS));
      }

      // Not while typing : Escape then only leaves the text
      if (ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows) && !busy_ &&
         (ImGui::IsKeyPressed(ImGuiKey_Escape, false) || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false)))
         open_ = false;
      busy_ = ImGui::IsAnyItemActive();

      if (!enter.empty())
         ReadFolder(enter);
      else if (!chosen.empty() && save_)
         name_ = chosen;
      else if (!chosen.empty())
         Choose(chosen);
      else if (save && !name_.empty())
         Choose(name_);
   }
   ImGui::End();
}
