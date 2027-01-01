#include "editor_app.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>

void draw_top_bar(EditorApp &app)
{
  if (!ImGui::BeginMainMenuBar()) return;

  if (ImGui::BeginMenu("File")) {
    if (ImGui::MenuItem("New", "Ctrl+N")) {
      app.new_scene();
    }
    if (ImGui::MenuItem("Open", "Ctrl+O")) app.open_scene(app.scenePath);
    if (ImGui::MenuItem("Save", "Ctrl+S")) app.save_scene(app.scenePath);
    ImGui::Separator();
    if (ImGui::MenuItem("Import .level.blk (stub)")) {
      std::string p = app.scenePath;
      size_t dot = p.rfind('.');
      if (dot != std::string::npos) p = p.substr(0, dot) + ".blk";
      std::string err;
      if (app.doc.import_blk(p, &err)) {
        app.asset_log("imported stub %s (%d nodes)", p.c_str(), (int)app.doc.nodes.size());
        app.log("import stub: %s", p.c_str());
      } else {
        app.asset_log("import failed: %s", err.c_str());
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
    ImGui::EndMenu();
  }

  if (ImGui::BeginMenu("Help")) {
    ImGui::TextDisabled("Fleeb Studio");
    ImGui::TextDisabled("RMB drag: look   RMB + WASD/QE: fly");
    ImGui::TextDisabled("MMB drag: orbit   Shift+MMB: pan   Wheel: zoom");
    ImGui::EndMenu();
  }

  ImGui::EndMainMenuBar();
}

void draw_main_toolbar(EditorApp &app)
{
  ImGui::Begin("Main Toolbar", nullptr, ImGuiWindowFlags_NoDecoration |
      ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings |
      ImGuiWindowFlags_NoDocking);
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(9.0f, 5.0f));
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.0f, 4.0f));
  if (ImGui::Button("Save")) app.save_scene(app.scenePath);
  ImGui::SameLine();
  ImGui::TextDisabled("Mode");
  ImGui::SameLine();
  const char *workspaceName = app.workspace == Workspace::Scene ? "Scene" :
      app.workspace == Workspace::Landscape ? "Landscape" : "Motion";
  ImGui::SetNextItemWidth(132.0f);
  if (ImGui::BeginCombo("##workspace_mode", workspaceName, ImGuiComboFlags_HeightLargest)) {
    if (ImGui::Selectable("Scene", app.workspace == Workspace::Scene))
      app.workspace = Workspace::Scene;
    if (ImGui::Selectable("Landscape", app.workspace == Workspace::Landscape))
      app.workspace = Workspace::Landscape;
    if (ImGui::Selectable("Motion", app.workspace == Workspace::Animation))
      app.workspace = Workspace::Animation;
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
    add("Box", "Box");
    add("Sphere", "Sphere");
    add("Plane", "Plane");
    ImGui::Separator();
    add("Point Light", "Light", "Point");
    add("Spot Light", "Light", "Spot");
    add("Directional Light", "Light", "Directional");
    ImGui::Separator();
    add("Marker", "Marker");
    ImGui::EndPopup();
  }
  ImGui::SameLine();
  if (ImGui::Button("Play")) app.launch_game();
  if (ImGui::IsItemHovered()) ImGui::SetTooltip("Run the current scene (F5)");
  ImGui::PopStyleVar(2);
  ImGui::End();
}
