#include "editor_app.h"
#include "material_palette.h"
#include "ui_theme.h"

#include <cstdio>
#include <cstring>
#include <string>

static const char *kTypes[] = {"Node", "Box", "Plane", "Sphere", "Capsule", "Light", "Camera", "Group", "Mesh", "Marker"};

static void edit_environment(EditorApp &app)
{
  Environment &e = app.doc.environment;
  auto edit_float = [&](const char *label, float &value, float step = 0.1f) {
    float edited = value;
    ImGui::PushFont(StudioTheme::mono_font(), 0.0f);
    bool changed = ImGui::DragFloat(label, &edited, step);
    ImGui::PopFont();
    if (ImGui::IsItemActivated()) app.snapshot();
    if (changed) value = edited;
  };
  auto edit_color = [&](const char *label, std::array<float, 3> &value) {
    auto edited = value;
    bool changed = ImGui::ColorEdit3(label, edited.data());
    if (ImGui::IsItemActivated()) app.snapshot();
    if (changed) value = edited;
  };

  ImGui::Text("Environment / Lighting");
  ImGui::Separator();
  if (ImGui::CollapsingHeader("Sun", ImGuiTreeNodeFlags_DefaultOpen)) {
    edit_float("Elevation", e.sunElevation, 0.5f);
    edit_float("Azimuth", e.sunAzimuth, 0.5f);
    edit_color("Sun color", e.sunColor);
    edit_float("Sun intensity", e.sunIntensity);
  }
  if (ImGui::CollapsingHeader("Ambient / Sky", ImGuiTreeNodeFlags_DefaultOpen)) {
    edit_color("Ambient sky", e.ambientColor);
    edit_color("Ground bounce", e.groundColor);
    edit_float("Ambient intensity", e.ambientIntensity);
    edit_color("Sky top", e.skyTop);
    edit_color("Sky horizon", e.skyHorizon);
  }
  if (ImGui::CollapsingHeader("Fog")) {
    bool fogEnabled = e.fogEnabled;
    if (ImGui::Checkbox("Enable fog", &fogEnabled)) {
      app.snapshot();
      e.fogEnabled = fogEnabled;
    }
    edit_color("Fog color", e.fogColor);
    edit_float("Fog start", e.fogStart);
    edit_float("Fog end", e.fogEnd);
    e.fogStart = std::max(0.0f, e.fogStart);
    e.fogEnd = std::max(e.fogStart + 0.01f, e.fogEnd);
  }
  if (ImGui::CollapsingHeader("Display", ImGuiTreeNodeFlags_DefaultOpen)) {
    edit_float("Exposure", e.exposure, 0.02f);
    const char *modes[] = {"None", "ACES", "Reinhard"};
    int mode = e.tonemap == "None" ? 0 : e.tonemap == "Reinhard" ? 2 : 1;
    if (ImGui::Combo("Tonemapping", &mode, modes, IM_ARRAYSIZE(modes))) {
      app.snapshot();
      e.tonemap = modes[mode];
    }
  }
}

static void draw_inspector_contents(EditorApp &app, bool compact)
{
  if (app.selected == 0) {
    edit_environment(app);
    return;
  }
  Node *n = app.selected > 0 ? app.doc.find(app.selected) : nullptr;
  if (!n) {
    ImGui::TextDisabled("select Environment or a node in the Outliner");
    return;
  }

  char tagBuf[256];
  std::snprintf(tagBuf, sizeof(tagBuf), "%s", n->tags.c_str());
  static char newKey[64] = "";
  static char newVal[128] = "";

  if (compact) {
    ImGui::Text("%s", n->name.c_str());
    ImGui::TextDisabled("%s", n->type.c_str());
    ImGui::Separator();
  }

  if (!compact) {
    char nameBuf[128];
    std::snprintf(nameBuf, sizeof(nameBuf), "%s", n->name.c_str());
    ImGui::PushFont(StudioTheme::mono_font(), 0.0f);
    ImGui::Text("id %d   parent %d", n->id, n->parent);
    ImGui::PopFont();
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

  }

  bool hasMaterial = n->type != "Node" && n->type != "Group" &&
                     n->type != "Camera" && n->type != "Light";
  if (!compact || hasMaterial) {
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
  }

  if (n->type == "Light") {
    ImGui::Separator();
    ImGui::Text("Light");
    const char *lightTypes[] = {"Directional", "Point", "Spot"};
    int lightType = n->light.type == "Directional" ? 0 : n->light.type == "Spot" ? 2 : 1;
    if (ImGui::Combo("Light type", &lightType, lightTypes, IM_ARRAYSIZE(lightTypes))) {
      app.snapshot();
      n->light.type = lightTypes[lightType];
    }
    auto lightColor = n->light.color;
    bool colorChanged = ImGui::ColorEdit3("Light color", lightColor.data());
    if (ImGui::IsItemActivated()) app.snapshot();
    if (colorChanged) n->light.color = lightColor;
    float intensity = n->light.intensity;
    ImGui::PushFont(StudioTheme::mono_font(), 0.0f);
    bool intensityChanged = ImGui::DragFloat("Intensity", &intensity, 0.05f, 0.0f, 100.0f);
    if (ImGui::IsItemActivated()) app.snapshot();
    if (intensityChanged) n->light.intensity = std::max(0.0f, intensity);
    if (n->light.type != "Directional") {
      float range = n->light.range;
      bool rangeChanged = ImGui::DragFloat("Range", &range, 0.1f, 0.1f, 500.0f);
      if (ImGui::IsItemActivated()) app.snapshot();
      if (rangeChanged) n->light.range = std::max(0.1f, range);
    }
    if (n->light.type == "Spot") {
      float angle = n->light.spotAngle;
      bool angleChanged = ImGui::SliderFloat("Spot angle", &angle, 1.0f, 89.0f);
      if (ImGui::IsItemActivated()) app.snapshot();
      if (angleChanged) n->light.spotAngle = angle;
    }
    ImGui::PopFont();
  }

  ImGui::Separator();
  auto edit_vector = [&](const char *label, float *value) {
    const ImVec4 axisColors[] = {StudioTheme::tokens().axisX,
                                 StudioTheme::tokens().axisY,
                                 StudioTheme::tokens().axisZ};
    ImGui::TextDisabled("%s", label);
    ImGui::SameLine(94.0f);
    float fieldWidth = (ImGui::GetContentRegionAvail().x - 12.0f) / 3.0f;
    ImGui::PushFont(StudioTheme::mono_font(), 0.0f);
    for (int axis = 0; axis < 3; ++axis) {
      if (axis) ImGui::SameLine(0.0f, 6.0f);
      char id[16];
      std::snprintf(id, sizeof(id), "##%s_%d", label, axis);
      ImGui::PushID(id);
      ImGui::PushStyleColor(ImGuiCol_Text, axisColors[axis]);
      ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 7.0f);
      ImGui::SetNextItemWidth(fieldWidth);
      bool changed = ImGui::InputFloat("", &value[axis], 0.0f, 0.0f, "%.3f");
      ImGui::PopStyleVar();
      ImGui::PopStyleColor();
      if (ImGui::IsItemActivated()) app.snapshot();
      (void)changed;
      ImGui::PopID();
    }
    ImGui::PopFont();
  };
  float *values[] = {n->pos, n->rot, n->scale};
  edit_vector("Position", values[0]);
  edit_vector("Rotation", values[1]);
  edit_vector("Scale", values[2]);
  ImGui::TextDisabled("Rotation in degrees");

  if (!compact) {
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

  }
}


void draw_inspector_panel(EditorApp &app)
{
  ImGui::Begin("Inspector", nullptr, ImGuiWindowFlags_NoCollapse);
  draw_inspector_contents(app, false);
  ImGui::End();
}

void draw_contextual_inspector(EditorApp &app)
{
  draw_inspector_contents(app, true);
}
