#include "editor_app.h"
#include "viewport_helpers.h"
#include "ui_theme.h"
#include "filesystem_navigation.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

void draw_filesystem_panel(EditorApp &app)
{
  namespace fs = std::filesystem;
  ImGui::PushStyleColor(ImGuiCol_WindowBg, StudioTheme::tokens().panelBg);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(9.0f, 8.0f));
  ImGui::Begin("Asset Drawer", nullptr, main_panel_window_flags(app.layoutUnlocked) | ImGuiWindowFlags_NoTitleBar);

  static char search[128] = "";
  const fs::path root = StudioFilesystem::project_root(app.projectDir);
  fs::path current = StudioFilesystem::clamp_to_root(app.fsDir, root);
  app.fsDir = current.string();
  if (ImGui::IsWindowHovered() && ImGui::IsMouseClicked(3) &&
      StudioFilesystem::navigate_back(app.fsDir, app.fsBackHistory, root))
    search[0] = '\0';
  current = app.fsDir;

  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(6.0f, 3.0f));
  ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 7.0f);
  ImGui::BeginDisabled(app.fsBackHistory.empty());
  if (ImGui::SmallButton("<") &&
      StudioFilesystem::navigate_back(app.fsDir, app.fsBackHistory, root))
    search[0] = '\0';
  ImGui::EndDisabled();
  ImGui::SameLine(0.0f, 4.0f);
  ImGui::BeginDisabled(current == root);
  if (ImGui::SmallButton("↑")) {
    const fs::path parent = StudioFilesystem::parent_folder(current, root);
    StudioFilesystem::navigate_to(app.fsDir, app.fsBackHistory, parent, root);
    search[0] = '\0';
  }
  ImGui::EndDisabled();
  ImGui::SameLine(0.0f, 5.0f);
  ImGui::PushStyleColor(ImGuiCol_Text, StudioTheme::tokens().folder);
  const auto crumbs = StudioFilesystem::breadcrumbs(current, root);
  for (size_t i = 0; i < crumbs.size(); ++i) {
    if (i) {
      ImGui::SameLine(0.0f, 2.0f);
      ImGui::TextDisabled("/");
      ImGui::SameLine(0.0f, 2.0f);
    }
    const std::string label = i == 0 ? root.filename().string()
                                     : crumbs[i].filename().string();
    if (ImGui::SmallButton(label.c_str())) {
      StudioFilesystem::navigate_to(app.fsDir, app.fsBackHistory, crumbs[i], root);
      search[0] = '\0';
    }
    if (i + 1 < crumbs.size()) ImGui::SameLine(0.0f, 2.0f);
  }
  ImGui::PopStyleColor();
  ImGui::PopStyleVar(2);
  current = app.fsDir;

  ImGui::SetNextItemWidth(-1.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 8.0f);
  ImGui::PushStyleColor(ImGuiCol_FrameBg, StudioTheme::tokens().elevatedBg);
  ImGui::InputTextWithHint("##asset_search", "Search assets...", search, sizeof(search));
  ImGui::PopStyleColor();
  ImGui::PopStyleVar();
  ImGui::Separator();

  std::vector<std::string> dirs, files;
  std::error_code ec;
  for (fs::directory_iterator it{app.fsDir, ec}, end; it != end && !ec; it.increment(ec)) {
    const std::string name = it->path().filename().string();
    if (name.empty() || name[0] == '.') continue;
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
  auto draw_row = [&](const std::string &name, const char *kind, const ImVec4 &tint,
                      const std::function<void()> &activate) {
    ImGui::PushID(name.c_str());
    ImGui::PushStyleColor(ImGuiCol_Text, tint);
    ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(tint.x, tint.y, tint.z, 0.14f));
    ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(tint.x, tint.y, tint.z, 0.24f));
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(6.0f, 4.0f));
    const std::string label = std::string(kind) + "   " + name;
    if (ImGui::Selectable(label.c_str(), false, ImGuiSelectableFlags_None,
                         ImVec2(0.0f, 25.0f))) activate();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(3);
    ImGui::PopID();
  };

  for (const std::string &dir : dirs) {
    if (!matches_search(dir)) continue;
    draw_row(dir, "▸", StudioTheme::tokens().folder, [&]() {
      StudioFilesystem::navigate_to(app.fsDir, app.fsBackHistory,
          fs::path(app.fsDir) / dir, root);
      search[0] = '\0';
      app.asset_log("browse %s", app.fsDir.c_str());
    });
  }

  for (const std::string &file : files) {
    if (!matches_search(file)) continue;
    const fs::path full = fs::path(app.fsDir) / file;
    const std::string ext = full.extension().string();
    const ImVec4 *tint = &StudioTheme::tokens().mesh;
    const char *kind = "MESH";
    if (ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".tga") {
      tint = &StudioTheme::tokens().texture; kind = "IMG";
    } else if (ext == ".mat" || ext == ".json") {
      tint = &StudioTheme::tokens().material; kind = "MAT";
    } else if (ext == ".glsl" || ext == ".shader") {
      tint = &StudioTheme::tokens().shader; kind = "SHD";
    } else if (ext == ".wav" || ext == ".ogg") {
      tint = &StudioTheme::tokens().audio; kind = "AUD";
    } else if (ext == ".cpp" || ext == ".h" || ext == ".hpp") {
      tint = &StudioTheme::tokens().mutedText; kind = "SRC";
    }
    draw_row(file, kind, *tint, [&]() {
      if (ext == ".json") app.open_scene(full.string());
      else if (ext == ".blk") app.log("select .blk (use File > Import .level.blk): %s", file.c_str());
      else app.asset_log("selected %s", file.c_str());
    });
  }
  ImGui::EndChild();
  ImGui::End();
  ImGui::PopStyleVar();
  ImGui::PopStyleColor();
}
