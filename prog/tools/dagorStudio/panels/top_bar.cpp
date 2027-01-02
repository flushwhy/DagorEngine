#include "editor_app.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>

void draw_top_bar(EditorApp &app)
{
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, 3.0f));
  if (!ImGui::BeginMainMenuBar()) {
    ImGui::PopStyleVar();
    return;
  }

  if (ImGui::BeginMenu("File")) {
    if (ImGui::MenuItem("New", "Ctrl+N")) app.new_scene();
    if (ImGui::MenuItem("Open", "Ctrl+O")) app.open_scene(app.scenePath);
    if (ImGui::BeginMenu("Open Demo")) {
      if (ImGui::MenuItem("City Walk Test")) {
        const std::string demo = "templates/city_walk_test/scene.json";
        app.open_scene(demo);
        if (app.doc.path == demo) { app.selected = 1; app.log("opened City Walk Test — press F5 to walk"); }
      }
      ImGui::EndMenu();
    }
    if (ImGui::MenuItem("Save", "Ctrl+S")) app.save_scene(app.scenePath);
    ImGui::Separator();
    if (ImGui::MenuItem("Import selected .blk")) {
      if (app.selectedBlkPath.empty()) {
        namespace fs = std::filesystem;
        const fs::path levels = fs::path(app.projectDir) / "levels";
        std::error_code error;
        if (fs::exists(levels, error)) {
          for (const auto &entry : fs::directory_iterator(levels, error)) {
            if (entry.is_regular_file() && entry.path().filename().string().find(".level.blk") != std::string::npos) {
              app.selectedBlkPath = entry.path().string();
              break;
            }
          }
        }
      }
      if (app.selectedBlkPath.empty()) app.log("select a .blk file in Assets first, or add a *.level.blk under project/levels");
      else {
        std::string error;
        if (app.doc.import_blk(app.selectedBlkPath, &error)) {
          app.sceneDirty = true;
          app.asset_log("imported DataBlock %s", app.selectedBlkPath.c_str());
        } else app.log("DataBlock import failed: %s", error.c_str());
      }
    }
    ImGui::EndMenu();
  }
  if (ImGui::BeginMenu("Edit")) {
    if (ImGui::MenuItem("Undo", "Ctrl+Z")) app.undo();
    if (ImGui::MenuItem("Redo", "Ctrl+Y")) app.redo();
    ImGui::EndMenu();
  }
  if (ImGui::BeginMenu("View")) {
    ImGui::MenuItem("Inspector fallback", nullptr, &app.showInspectorFallback);
    ImGui::Separator();
    ImGui::MenuItem("Unlock Layout", nullptr, &app.layoutUnlocked);
    ImGui::EndMenu();
  }
  if (ImGui::BeginMenu("Help")) {
    ImGui::TextDisabled("Fleeb Studio");
    ImGui::TextDisabled("RMB drag: orbit   RMB + WASD/QE: fly");
    ImGui::TextDisabled("Alt+LMB: orbit   Shift+Alt+LMB / MMB: pan");
    ImGui::TextDisabled("Alt+RMB / trackpad scroll: zoom   WASD/QE: fly");
    ImGui::EndMenu();
  }

  const float rightStart = std::max(230.0f, ImGui::GetWindowWidth() - 390.0f);
  ImGui::SameLine(rightStart);
  ImGui::TextDisabled("Mode");
  ImGui::SameLine();
  const char *mode = app.workspace == Workspace::Scene ? "Scene" :
      app.workspace == Workspace::Landscape ? "Landscape" : "Motion";
  ImGui::SetNextItemWidth(112.0f);
  if (ImGui::BeginCombo("##workspace_mode", mode)) {
    if (ImGui::Selectable("Scene", app.workspace == Workspace::Scene)) app.workspace = Workspace::Scene;
    if (ImGui::Selectable("Landscape", app.workspace == Workspace::Landscape)) app.workspace = Workspace::Landscape;
    if (ImGui::Selectable("Motion", app.workspace == Workspace::Animation)) app.workspace = Workspace::Animation;
    ImGui::EndCombo();
  }
  ImGui::SameLine();
  if (ImGui::Button("+ Add")) ImGui::OpenPopup("add_scene_item");
  if (ImGui::BeginPopup("add_scene_item")) {
    auto add = [&](const char *label, const char *type, const char *lightType = nullptr) {
      if (!ImGui::MenuItem(label)) return;
      app.snapshot();
      app.selected = app.doc.add_node(label, type, app.selected > 0 ? app.selected : 1);
      if (lightType) app.doc.find(app.selected)->light.type = lightType;
      app.contextInspectorOpen = true;
      app.contextInspectorPinned = false;
      app.contextPositionInitialized = false;
      app.log("added %s", label);
    };
    add("Box", "Box"); add("Sphere", "Sphere"); add("Plane", "Plane");
    ImGui::Separator();
    add("Point Light", "Light", "Point"); add("Spot Light", "Light", "Spot");
    add("Directional Light", "Light", "Directional");
    ImGui::Separator(); add("Marker", "Marker");
    ImGui::EndPopup();
  }
  ImGui::SameLine();
  if (ImGui::Button(app.playing ? "Stop" : "Play")) app.launch_game();
  ImGui::SameLine();
  ImGui::TextColored(app.sceneDirty ? ImVec4(0.88f, 0.69f, 0.38f, 1.0f)
                                    : ImVec4(0.48f, 0.73f, 0.66f, 1.0f),
                     app.sceneDirty ? "● Unsaved" : "✓ Saved");
  ImGui::EndMainMenuBar();
  ImGui::PopStyleVar();
}
