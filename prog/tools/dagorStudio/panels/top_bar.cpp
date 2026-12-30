#include "editor_app.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>

static void workspace_button(EditorApp &app, Workspace ws, const char *label, const char *key)
{
  bool active = app.workspace == ws;
  if (active) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.20f, 0.42f, 0.55f, 1.0f));
  if (ImGui::Button(label)) app.workspace = ws;
  if (active) ImGui::PopStyleColor();
  if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", key);
}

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

  float available = ImGui::GetContentRegionAvail().x;
  if (available > 650) {
    ImGui::SameLine();
    ImGui::SetNextItemWidth(std::min(280.0f, available - 600.0f));
    ImGui::InputText("##scene_path", app.scenePath, sizeof(app.scenePath));
    ImGui::SameLine();
    ImGui::TextDisabled("|");
  }
  ImGui::SameLine();
  workspace_button(app, Workspace::Scene, "[Scene]", "Ctrl+1");
  ImGui::SameLine();
  workspace_button(app, Workspace::Landscape, "[Landscape]", "Ctrl+2");
  ImGui::SameLine();
  workspace_button(app, Workspace::Animation, "[Animation]", "Ctrl+3");

  if (app.workspace == Workspace::Animation) {
    ImGui::SameLine();
    if (ImGui::Button("Play")) { app.animPlaying = true; app.animationPreview = true; }
    ImGui::SameLine();
    if (ImGui::Button("Pause")) app.animPlaying = false;
    ImGui::SameLine();
    if (ImGui::Button("Stop")) { app.animPlaying = false; app.animTime = 0; }
  } else {
    ImGui::SameLine();
    if (ImGui::Button("Play game")) app.launch_game();
  }
  if (ImGui::GetContentRegionAvail().x > 180) {
    ImGui::SameLine();
    ImGui::TextDisabled("Ctrl+Z/Y  T/R/S");
  }

  ImGui::EndMainMenuBar();
}
