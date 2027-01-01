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
};

const DesignTokens &tokens();
void apply_style(float dpiScale);
void load_fonts(ImGuiIO &io);
ImFont *mono_font();
bool tokens_valid();

} // namespace StudioTheme
