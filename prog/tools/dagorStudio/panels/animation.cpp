#include "editor_app.h"
#include "viewport_helpers.h"
#include "ui_theme.h"

#include <algorithm>
#include <vector>

void draw_animation_panel(EditorApp &app)
{
  ImGui::Begin("Motion", nullptr, main_panel_window_flags(app.layoutUnlocked));
  app.animationPreview = true;
  draw_viewport_toolbar(app);
  ImGui::Separator();

  std::vector<int> animatedNodes;
  for (const Node &node : app.doc.nodes) {
    bool hasAnimation = !node.keys[0].empty() || !node.keys[1].empty() ||
                        !node.keys[2].empty();
    if (hasAnimation) animatedNodes.push_back(node.id);
  }

  Node *selected = app.doc.find(app.selected);
  const char *clipName = selected && !selected->keys[0].empty()
      ? selected->name.c_str() : "Select animated object";
  ImGui::SetNextItemWidth(190.0f);
  if (ImGui::BeginCombo("Clip / State", clipName)) {
    for (int nodeId : animatedNodes) {
      const Node *node = app.doc.find(nodeId);
      if (!node) continue;
      bool active = nodeId == app.selected;
      if (ImGui::Selectable(node->name.c_str(), active)) {
        app.selected = nodeId;
        app.contextInspectorOpen = true;
        if (!app.contextInspectorPinned) app.contextPositionInitialized = false;
      }
      if (active) ImGui::SetItemDefaultFocus();
    }
    ImGui::EndCombo();
  }

  ImGui::SameLine();
  if (ImGui::Button(app.animPlaying ? "Pause" : "Play")) {
    app.animPlaying = !app.animPlaying;
    app.animationPreview = true;
  }
  ImGui::SameLine();
  if (ImGui::Button("Stop")) {
    app.animPlaying = false;
    app.animTime = 0.0f;
  }

  const char *speedLabels[] = {"0.25x", "0.5x", "1x", "2x", "4x"};
  const float speedValues[] = {0.25f, 0.5f, 1.0f, 2.0f, 4.0f};
  int speedIndex = 2;
  for (int index = 0; index < IM_ARRAYSIZE(speedValues); ++index)
    if (app.animSpeed == speedValues[index]) speedIndex = index;
  ImGui::SameLine();
  ImGui::SetNextItemWidth(88.0f);
  if (ImGui::Combo("Speed", &speedIndex, speedLabels, IM_ARRAYSIZE(speedLabels)))
    app.animSpeed = speedValues[speedIndex];

  float duration = std::max(0.01f, app.doc.duration);
  ImGui::SameLine();
  ImGui::SetNextItemWidth(-1.0f);
  ImGui::PushFont(StudioTheme::mono_font(), 0.0f);
  if (ImGui::SliderFloat("##motion_time", &app.animTime, 0.0f, duration, "%.2f s"))
    app.animPlaying = false;
  ImGui::PopFont();
  draw_viewport_canvas(app, false);
  draw_viewport_context_inspector(app);
  ImGui::End();
}
