#include "editor_app.h"
#include "viewport_helpers.h"
#include "ui_theme.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

void draw_filesystem_panel(EditorApp &app)
{
  ImGui::PushStyleColor(ImGuiCol_WindowBg, StudioTheme::tokens().panelBg);
  ImGui::Begin("Asset Drawer", nullptr, main_panel_window_flags(app.layoutUnlocked));
  StudioTheme::card_header("Asset Drawer", "Project files");
  namespace fs = std::filesystem;

  static char buf[260];
  static char search[128] = "";
  static std::string lastDir;
  if (lastDir != app.fsDir) {
    std::snprintf(buf, sizeof(buf), "%s", app.fsDir.c_str());
    lastDir = app.fsDir;
  }

  ImGui::SetNextItemWidth(-70);
  ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 12.0f);
  ImGui::PushStyleColor(ImGuiCol_FrameBg, StudioTheme::tokens().elevatedBg);
  ImGui::InputTextWithHint("##root", "Search or enter a folder path...", buf, sizeof(buf));
  ImGui::PopStyleColor();
  ImGui::PopStyleVar();
  ImGui::SameLine();
  if (ImGui::Button("Go")) {
    app.fsDir = buf;
    app.log("filesystem root: %s", app.fsDir.c_str());
  }
  if (ImGui::Button("Up")) {
    fs::path p(app.fsDir);
    if (p.has_parent_path()) app.fsDir = p.parent_path().string();
  }
  ImGui::SameLine();
  ImGui::SetNextItemWidth(-1.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 12.0f);
  ImGui::InputTextWithHint("##asset_search", "Search assets...", search, sizeof(search));
  ImGui::PopStyleVar();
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
  auto matches_search = [&](const std::string &name) {
    if (!search[0]) return true;
    std::string value = name;
    std::string query = search;
    std::transform(value.begin(), value.end(), value.begin(),
        [](unsigned char c) { return (char)std::tolower(c); });
    std::transform(query.begin(), query.end(), query.begin(),
        [](unsigned char c) { return (char)std::tolower(c); });
    return value.find(query) != std::string::npos;
  };

  ImGui::BeginChild("entries", ImVec2(0, 0), false);
  const float tileWidth = 148.0f;
  const int tileColumns = std::max(1, (int)(ImGui::GetContentRegionAvail().x / (tileWidth + 7.0f)));
  int tileColumn = 0;
  auto draw_tile = [&](const std::string &name, const char *kind, const ImVec4 &tint,
                       const std::function<void()> &activate) {
    ImGui::PushID(name.c_str());
    ImGui::PushStyleColor(ImGuiCol_ChildBg, StudioTheme::tokens().elevatedBg);
    ImGui::PushStyleColor(ImGuiCol_Border, tint);
    ImGui::BeginChild("tile", ImVec2(tileWidth, 66.0f), ImGuiChildFlags_Borders,
        ImGuiWindowFlags_NoScrollbar);
    ImGui::TextColored(tint, "%s", kind);
    ImGui::TextDisabled("%.19s", name.c_str());
    if (ImGui::IsWindowHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) activate();
    ImGui::EndChild();
    ImGui::PopStyleColor(2);
    ImGui::PopID();
    ++tileColumn;
    if (tileColumn >= tileColumns) {
      ImGui::NewLine();
      tileColumn = 0;
    } else {
      ImGui::SameLine(0.0f, 7.0f);
    }
  };
  for (const std::string &d : dirs) {
    if (!matches_search(d)) continue;
    draw_tile(d, "FOLDER", StudioTheme::tokens().folder, [&]() {
      app.fsDir = (fs::path(app.fsDir) / d).string();
      app.asset_log("browse %s", app.fsDir.c_str());
    });
  }
  for (const std::string &f : files) {
    if (!matches_search(f)) continue;
    fs::path full = fs::path(app.fsDir) / f;
    std::string ext = full.extension().string();
    const ImVec4 *tint = &StudioTheme::tokens().mesh;
    const char *kind = "MESH";
    if (ext == ".png" || ext == ".jpg" || ext == ".tga") { tint = &StudioTheme::tokens().texture; kind = "TEXTURE"; }
    else if (ext == ".mat" || ext == ".json") { tint = &StudioTheme::tokens().material; kind = "MATERIAL"; }
    else if (ext == ".glsl" || ext == ".shader") { tint = &StudioTheme::tokens().shader; kind = "SHADER"; }
    else if (ext == ".wav" || ext == ".ogg") { tint = &StudioTheme::tokens().audio; kind = "AUDIO"; }
    draw_tile(f, kind, *tint, [&]() {
      if (ext == ".json") app.open_scene(full.string());
      else if (ext == ".blk") app.log("select .blk (use File > Import .level.blk): %s", f.c_str());
      else app.asset_log("selected %s", f.c_str());
    });
  }
  ImGui::EndChild();
  ImGui::End();
  ImGui::PopStyleColor();
}
