#pragma once

#include <imgui.h>

namespace StudioTheme {

struct DesignTokens {
  ImVec4 windowBg;
  ImVec4 panelBg;
  ImVec4 elevatedBg;
  ImVec4 border;
  ImVec4 text;
  ImVec4 mutedText;
  ImVec4 accent;
  ImVec4 accentSoft;
  ImVec4 cardGap;
  ImVec4 axisX;
  ImVec4 axisY;
  ImVec4 axisZ;
  ImVec4 mesh;
  ImVec4 folder;
  ImVec4 texture;
  ImVec4 material;
  ImVec4 shader;
  ImVec4 audio;
};

const DesignTokens &tokens();
void apply_style(float dpiScale);
void load_fonts(ImGuiIO &io);
ImFont *mono_font();
bool tokens_valid();
bool pill_tab(const char *label, bool active);
void card_header(const char *title, const char *subtitle = nullptr);

} // namespace StudioTheme
