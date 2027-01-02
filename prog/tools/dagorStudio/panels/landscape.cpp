#include "editor_app.h"
#include "viewport_helpers.h"
#include "ui_theme.h"
#include <algorithm>

void draw_landscape_panel(EditorApp &app)
{
  ImGui::Begin("Landscape", nullptr, main_panel_window_flags(app.layoutUnlocked));
  const char *brushes[] = {"Raise", "Lower", "Smooth", "Flatten", "Paint Layer"};
  int brush = (int)app.brush;
  ImGui::TextUnformatted("Brush");
  ImGui::SameLine();
  ImGui::SetNextItemWidth(110);
  if (ImGui::Combo("##brush", &brush, brushes, IM_ARRAYSIZE(brushes))) app.brush = (BrushKind)brush;
  auto slider=[&](const char *label, const char *id, float *value, float lo, float hi, const char *format) {
    ImGui::SameLine();
    ImGui::TextUnformatted(label);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(72);
    ImGui::PushFont(StudioTheme::mono_font(), 0.0f);
    ImGui::SliderFloat(id, value, lo, hi, format);
    ImGui::PopFont();
  };
  slider("Radius","##radius",&app.brushRadius,1,16,"%.1f");
  slider("Strength","##strength",&app.brushStrength,0.05f,1,"%.2f");
  slider("Falloff","##falloff",&app.brushFalloff,0.2f,4,"%.2f");
  ImGui::SameLine();
  if (ImGui::Button("Reset")) {
    app.snapshot();
    app.reset_height();
    app.asset_log("Heightmap reset");
  }
  ImGui::Checkbox("Wireframe", &app.terrainWire);
  ImGui::SameLine();
  ImGui::TextDisabled("LMB sculpt   RMB orbit   MMB pan   wheel zoom");
  ImGui::Separator();
  draw_viewport_canvas(app, true);
  ImGui::End();
}
