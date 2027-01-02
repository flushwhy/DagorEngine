#include "editor_app.h"
#include "viewport_helpers.h"
#include "ui_theme.h"
#include "filesystem_navigation.h"
#include "gltf_loader.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <functional>
#include <cstdio>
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

  auto draw_navigation_button = [](const char *id, const char *glyph, bool disabled) {
    const ImVec2 size(26.0f, 24.0f);
    const ImVec2 cursor = ImGui::GetCursorScreenPos();
    ImGui::BeginDisabled(disabled);
    const bool clicked = ImGui::InvisibleButton(id, size);
    const bool hovered = ImGui::IsItemHovered();
    const bool active = ImGui::IsItemActive();
    ImDrawList *draw = ImGui::GetWindowDrawList();
    const ImU32 fill = ImGui::GetColorU32(active ? StudioTheme::tokens().accent
        : hovered ? StudioTheme::tokens().accentSoft : StudioTheme::tokens().elevatedBg);
    const ImU32 text = ImGui::GetColorU32(disabled ? StudioTheme::tokens().mutedText
        : StudioTheme::tokens().text);
    draw->AddRectFilled(cursor, ImVec2(cursor.x + size.x, cursor.y + size.y),
        fill, 6.0f);
    const ImVec2 glyphSize = ImGui::CalcTextSize(glyph);
    draw->AddText(ImVec2(cursor.x + (size.x - glyphSize.x) * 0.5f,
        cursor.y + (size.y - glyphSize.y) * 0.5f), text, glyph);
    ImGui::EndDisabled();
    return clicked;
  };

  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(5.0f, 4.0f));
  const bool back_clicked = draw_navigation_button("##assets_back", "<",
      app.fsBackHistory.empty());
  ImGui::SameLine(0.0f, 5.0f);
  const bool up_clicked = draw_navigation_button("##assets_up", "^", current == root);
  if (back_clicked) {
    StudioFilesystem::navigate_back(app.fsDir, app.fsBackHistory, root);
    search[0] = '\0';
  }
  if (up_clicked) {
    const fs::path parent = StudioFilesystem::parent_folder(current, root);
    StudioFilesystem::navigate_to(app.fsDir, app.fsBackHistory, parent, root);
    search[0] = '\0';
  }
  ImGui::PopStyleVar();
  ImGui::SetNextItemWidth(-1.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 8.0f);
  ImGui::PushStyleColor(ImGuiCol_FrameBg, StudioTheme::tokens().elevatedBg);
  ImGui::InputTextWithHint("##asset_search", "Search assets...", search, sizeof(search));
  ImGui::PopStyleColor();
  ImGui::PopStyleVar();
  const auto crumbs = StudioFilesystem::breadcrumbs(current, root);
  ImGui::PushStyleColor(ImGuiCol_Text, StudioTheme::tokens().folder);
  for (size_t i = 0; i < crumbs.size(); ++i) {
    if (i) {
      ImGui::SameLine(0.0f, 3.0f);
      ImGui::TextDisabled("/");
      ImGui::SameLine(0.0f, 3.0f);
    }
    const std::string label = i == 0 ? root.filename().string()
                                     : crumbs[i].filename().string();
    if (ImGui::SmallButton(label.c_str())) {
      StudioFilesystem::navigate_to(app.fsDir, app.fsBackHistory, crumbs[i], root);
      search[0] = '\0';
      current = app.fsDir;
    }
  }
  ImGui::PopStyleColor();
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

  bool openBlkPreview = false;
  bool openGltfPreview = false;
  for (const std::string &file : files) {
    if (!matches_search(file)) continue;
    const fs::path full = fs::path(app.fsDir) / file;
    std::string ext = full.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return (char)std::tolower(c); });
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
      else if (ext == ".glb") {
        app.selectedGltfPath = full.string();
        app.gltfPreviewError.clear();
        if (!load_glb(app.selectedGltfPath, app.gltfPreview, &app.gltfPreviewError))
          app.log("GLB preview failed: %s", app.gltfPreviewError.c_str());
        openGltfPreview = true;
      }
      else if (ext == ".blk") {
        app.selectedBlkPath = full.string();
        app.blkPreviewError.clear();
        if (!app.doc.parse_blk(app.selectedBlkPath, app.blkPreview, &app.blkPreviewError))
          app.log("DataBlock preview failed: %s", app.blkPreviewError.c_str());
        else app.log("opened DataBlock preview: %s", file.c_str());
        openBlkPreview = true;
      }
      else app.asset_log("selected %s", file.c_str());
    });
  }
  if (openGltfPreview) ImGui::OpenPopup("gltf_mesh_preview");
  if (ImGui::BeginPopup("gltf_mesh_preview")) {
    ImGui::TextUnformatted(app.selectedGltfPath.c_str());
    ImGui::Separator();
    if (!app.gltfPreviewError.empty()) {
      ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.30f, 1.0f), "%s", app.gltfPreviewError.c_str());
    } else {
      ImGui::Text("Meshes: %zu", app.gltfPreview.meshes.size());
      ImGui::Text("Vertices: %zu", app.gltfPreview.vertex_count());
      ImGui::Text("Triangles: %zu", app.gltfPreview.triangle_count());
      ImGui::Text("Bounds: (%.3f, %.3f, %.3f) to (%.3f, %.3f, %.3f)",
          app.gltfPreview.boundsMin[0], app.gltfPreview.boundsMin[1], app.gltfPreview.boundsMin[2],
          app.gltfPreview.boundsMax[0], app.gltfPreview.boundsMax[1], app.gltfPreview.boundsMax[2]);
    }
    ImGui::Separator();
    ImGui::BeginDisabled(!app.gltfPreviewError.empty());
    if (ImGui::Button("Import to Scene")) {
      app.doc.snapshot();
      const int id = app.doc.add_node(fs::path(app.selectedGltfPath).stem().string(), "Mesh");
      Node *node = app.doc.find(id);
      node->assetPath = app.selectedGltfPath;
      for (int axis=0; axis<3; ++axis) {
        const float center=(app.gltfPreview.boundsMin[axis]+app.gltfPreview.boundsMax[axis])*0.5f;
        const float half=std::max(0.001f,(app.gltfPreview.boundsMax[axis]-app.gltfPreview.boundsMin[axis])*0.5f);
        node->pos[axis]=center; node->scale[axis]=half/0.7f;
      }
      app.selected=id; app.sceneDirty=true;
      app.asset_log("imported GLB %s", node->assetPath.c_str());
      ImGui::CloseCurrentPopup();
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Close")) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
  }
  if (openBlkPreview) ImGui::OpenPopup("datablock_preview");
  if (ImGui::BeginPopup("datablock_preview")) {
    ImGui::TextUnformatted(app.selectedBlkPath.c_str());
    ImGui::Separator();
    if (!app.blkPreviewError.empty()) {
      ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.30f, 1.0f), "%s", app.blkPreviewError.c_str());
    } else {
      std::function<void(const DataBlockNode &)> draw_block = [&](const DataBlockNode &block) {
        ImGui::PushID(&block);
        const std::string blockLabel = block.name + "  (line " + std::to_string(block.line) + ")";
        if (ImGui::TreeNode(blockLabel.c_str())) {
          for (const auto &value : block.values) {
            const std::string type = value.type.empty() ? "string?" : value.type;
            ImGui::BulletText("%s : %s = %s  [line %d]", value.name.c_str(), type.c_str(), value.value.c_str(), value.line);
          }
          for (const auto &child : block.children) draw_block(child);
          ImGui::TreePop();
        }
        ImGui::PopID();
      };
      for (const auto &block : app.blkPreview.blocks) draw_block(block);
    }
    ImGui::Separator();
    const bool canImport = app.blkPreviewError.empty() &&
        (app.selectedBlkPath.find(".level.blk") != std::string::npos ||
         app.selectedBlkPath.find("entities") != std::string::npos ||
         app.selectedBlkPath.find("lights.blk") != std::string::npos);
    ImGui::BeginDisabled(!canImport);
    if (ImGui::Button("Import to Scene")) {
      std::string error;
      if (app.doc.import_blk(app.selectedBlkPath, &error)) {
        app.sceneDirty = true;
        app.asset_log("imported DataBlock %s", app.selectedBlkPath.c_str());
        ImGui::CloseCurrentPopup();
      } else app.log("DataBlock import failed: %s", error.c_str());
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Close")) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
  }
  ImGui::EndChild();
  ImGui::End();
  ImGui::PopStyleVar();
  ImGui::PopStyleColor();
}
