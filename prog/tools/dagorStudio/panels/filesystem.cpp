#include "editor_app.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

void draw_filesystem_panel(EditorApp &app)
{
  ImGui::Begin("Asset Drawer", nullptr, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoDocking);
  namespace fs = std::filesystem;

  static char buf[260];
  static std::string lastDir;
  if (lastDir != app.fsDir) {
    std::snprintf(buf, sizeof(buf), "%s", app.fsDir.c_str());
    lastDir = app.fsDir;
  }

  ImGui::SetNextItemWidth(-70);
  ImGui::InputText("##root", buf, sizeof(buf));
  ImGui::SameLine();
  if (ImGui::Button("Go")) {
    app.fsDir = buf;
    app.log("filesystem root: %s", app.fsDir.c_str());
  }
  if (ImGui::Button("Up")) {
    fs::path p(app.fsDir);
    if (p.has_parent_path()) app.fsDir = p.parent_path().string();
  }
  ImGui::TextDisabled("%s", app.fsDir.c_str());
  ImGui::Separator();

  std::vector<std::string> dirs, files;
  std::error_code ec;
  for (fs::directory_iterator it{app.fsDir, ec}, end; it != end && !ec; it.increment(ec)) {
    std::string name = it->path().filename().string();
    if (it->is_directory(ec)) dirs.push_back(name);
    else files.push_back(name);
  }
  std::sort(dirs.begin(), dirs.end());
  std::sort(files.begin(), files.end());

  ImGui::BeginChild("entries", ImVec2(0, 0), true);
  for (const std::string &d : dirs) {
    if (ImGui::Selectable(("[D] " + d).c_str())) {
      app.fsDir = (fs::path(app.fsDir) / d).string();
      app.asset_log("browse %s", app.fsDir.c_str());
    }
  }
  for (const std::string &f : files) {
    if (ImGui::Selectable(f.c_str())) {
      fs::path full = fs::path(app.fsDir) / f;
      std::string ext = full.extension().string();
      if (ext == ".json") app.open_scene(full.string());
      else if (ext == ".blk") app.log("select .blk (use File > Import .level.blk): %s", f.c_str());
      else app.asset_log("selected %s", f.c_str());
    }
  }
  ImGui::EndChild();
  ImGui::End();
}
