#include "editor_app.h"
#include "material_palette.h"

#include <cstdio>
#include <cstring>
#include <string>

static const char *kTypes[] = {"Node", "Box", "Plane", "Sphere", "Capsule", "Light", "Camera", "Group", "Mesh", "Marker"};

void draw_inspector_panel(EditorApp &app)
{
  ImGui::Begin("Inspector", nullptr, ImGuiWindowFlags_NoCollapse);
  Node *n = app.selected > 0 ? app.doc.find(app.selected) : nullptr;
  if (!n) {
    ImGui::TextDisabled("select a node in the Scene Tree");
    ImGui::End();
    return;
  }

  char nameBuf[128], tagBuf[256];
  std::snprintf(nameBuf, sizeof(nameBuf), "%s", n->name.c_str());
  std::snprintf(tagBuf, sizeof(tagBuf), "%s", n->tags.c_str());
  static char newKey[64] = "";
  static char newVal[128] = "";

  ImGui::Text("id %d   parent %d", n->id, n->parent);
  ImGui::Separator();

  bool nameChanged = ImGui::InputText("Name", nameBuf, sizeof(nameBuf));
  if (ImGui::IsItemActivated()) app.snapshot();
  if (nameChanged) n->name = nameBuf;

  int type = 0;
  for (int i = 0; i < IM_ARRAYSIZE(kTypes); ++i)
    if (n->type == kTypes[i]) type = i;
  if (ImGui::Combo("Type", &type, kTypes, IM_ARRAYSIZE(kTypes))) {
    app.snapshot();
    n->type = kTypes[type];
  }
  if (ImGui::Checkbox("Visible", &n->visible)) {
    app.snapshot();
    // Checkbox already toggled; push the pre-toggle state back for undo.
    int idx = app.doc.index_of(n->id);
    if (idx >= 0) app.doc.undoStack.back().nodes[idx].visible = !n->visible;
  }

  const char *preview = studio_material(n->material).name;
  if (ImGui::BeginCombo("Material", preview)) {
    for (const auto &m : studioMaterials) {
      bool selected = n->material == m.name;
      if (ImGui::Selectable(m.name, selected)) {
        app.snapshot(); n->material = m.name;
      }
      if (selected) ImGui::SetItemDefaultFocus();
    }
    ImGui::EndCombo();
  }
  bool overrideColor = n->useColor;
  if (ImGui::Checkbox("Custom color", &overrideColor)) {
    app.snapshot();
    if (overrideColor) n->color = studio_material(n->material).rgba;
    n->useColor = overrideColor;
  }
  if (n->useColor) {
    auto color = n->color;
    bool changed = ImGui::ColorEdit4("Color", color.data());
    if (ImGui::IsItemActivated()) app.snapshot();
    if (changed) n->color = color;
  }

  ImGui::Separator();
  auto edit_vector = [&](const char *label, float *value) {
    float edited[3] = {value[0], value[1], value[2]};
    bool changed = ImGui::InputFloat3(label, edited);
    if (ImGui::IsItemActivated()) app.snapshot();
    if (changed) for (int i = 0; i < 3; ++i) value[i] = edited[i];
  };
  float *values[] = {n->pos, n->rot, n->scale};
  if (app.workspace == Workspace::Animation && app.timelineNode == n->id &&
      app.timelineTrack >= 0 && app.timelineTrack < 3 && app.timelineKey >= 0 &&
      app.timelineKey < (int)n->keys[app.timelineTrack].size()) {
    values[app.timelineTrack] = n->keys[app.timelineTrack][app.timelineKey].value.data();
    ImGui::TextDisabled("Editing selected key");
  }
  edit_vector("Position", values[0]);
  edit_vector("Rotation", values[1]);
  edit_vector("Scale", values[2]);
  ImGui::TextDisabled("Rotation in degrees");

  ImGui::Separator();
  bool tagsChanged = ImGui::InputText("Tags", tagBuf, sizeof(tagBuf));
  if (ImGui::IsItemActivated()) app.snapshot();
  if (tagsChanged) n->tags = tagBuf;

  ImGui::Text("Properties");
  ImGui::PushID("newprop");
  ImGui::SetNextItemWidth(110);
  ImGui::InputText("##key", newKey, sizeof(newKey));
  ImGui::SameLine();
  ImGui::SetNextItemWidth(-1);
  ImGui::InputText("##value", newVal, sizeof(newVal));
  if (ImGui::Button("Add property", ImVec2(-1, 0)) && newKey[0]) {
    app.snapshot();
    n->props.push_back({newKey, newVal});
    newKey[0] = newVal[0] = '\0';
  }
  ImGui::PopID();

  for (int i = 0; i < (int)n->props.size(); ++i) {
    ImGui::PushID(i);
    char key[64], val[128];
    std::snprintf(key, sizeof(key), "%s", n->props[i].first.c_str());
    std::snprintf(val, sizeof(val), "%s", n->props[i].second.c_str());
    ImGui::SetNextItemWidth(110);
    bool keyChanged = ImGui::InputText("##k", key, sizeof(key));
    if (ImGui::IsItemActivated()) app.snapshot();
    if (keyChanged) n->props[i].first = key;
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-30);
    bool valChanged = ImGui::InputText("##v", val, sizeof(val));
    if (ImGui::IsItemActivated()) app.snapshot();
    if (valChanged) n->props[i].second = val;
    ImGui::SameLine();
    if (ImGui::SmallButton("x")) {
      app.snapshot();
      n->props.erase(n->props.begin() + i);
      --i;
    }
    ImGui::PopID();
  }

  ImGui::End();
}
