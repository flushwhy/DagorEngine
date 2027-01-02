#include "ui_theme.h"

#include <algorithm>
#include <filesystem>

namespace StudioTheme {
namespace {

const DesignTokens kTokens = {
  {0.0784f, 0.0784f, 0.0784f, 1.0f}, // #141414 outer chrome
  {0.1176f, 0.1176f, 0.1176f, 1.0f}, // #1e1e1e panels
  {0.0941f, 0.0941f, 0.0941f, 1.0f}, // #181818 recessed surfaces
  {0.1725f, 0.1725f, 0.1725f, 1.0f}, // #2c2c2c borders
  {0.8627f, 0.8627f, 0.8627f, 1.0f}, // #dcdcdc text
  {0.5020f, 0.5020f, 0.5020f, 1.0f}, // #808080 muted
  {0.2902f, 0.5647f, 0.8510f, 1.0f}, // #4a90d9 accent
  {0.2902f, 0.5647f, 0.8510f, 0.22f}, // soft selected fill
  {0.055f, 0.055f, 0.055f, 1.0f}, // card gutter
  {0.86f, 0.34f, 0.38f, 1.0f}, // X
  {0.39f, 0.76f, 0.49f, 1.0f}, // Y
  {0.38f, 0.58f, 0.90f, 1.0f}, // Z
  {0.5255f, 0.8510f, 0.5765f, 1.0f}, // #86d993 scene nodes
  {0.4196f, 0.6196f, 0.9098f, 1.0f}, // #6b9ee8 folders
  {0.4196f, 0.6196f, 0.9098f, 1.0f}, // #6b9ee8 textures
  {0.83f, 0.66f, 0.40f, 1.0f}, // material
  {0.40f, 0.76f, 0.68f, 1.0f}, // shader
  {0.82f, 0.53f, 0.60f, 1.0f}  // audio
};

ImFont *gMonoFont = nullptr;

bool add_font_if_present(ImGuiIO &io, const char *path, float size, ImFont **out)
{
  std::error_code error;
  if (!std::filesystem::is_regular_file(path, error)) return false;

  ImFontConfig config;
  config.OversampleH = 3;
  config.OversampleV = 2;
  *out = io.Fonts->AddFontFromFileTTF(path, size, &config);
  return *out != nullptr;
}

} // namespace

const DesignTokens &tokens()
{
  return kTokens;
}

bool tokens_valid()
{
  return kTokens.windowBg.x > 0.0f && kTokens.panelBg.x > kTokens.windowBg.x &&
      kTokens.elevatedBg.x > 0.0f && kTokens.elevatedBg.w > 0.0f &&
      kTokens.accent.w > 0.0f &&
      kTokens.border.w > 0.0f && kTokens.axisX.x > 0.0f &&
      kTokens.axisY.y > 0.0f && kTokens.axisZ.z > 0.0f;
}

void load_fonts(ImGuiIO &io)
{
  ImFont *sans = nullptr;
  const char *systemSans[] = {
    "/System/Library/Fonts/SFNS.ttf",
    "/System/Library/Fonts/Supplemental/Arial.ttf",
    "prog/tools/commonData_base/fonts/roboto-regular.ttf"
  };
  for (const char *path : systemSans) {
    if (add_font_if_present(io, path, 15.0f, &sans)) break;
  }
  if (!sans) sans = io.Fonts->AddFontDefault();

  const char *monoPaths[] = {
    "/System/Library/Fonts/SFNSMono.ttf",
    "/System/Library/Fonts/Supplemental/Menlo.ttc",
    "prog/tools/commonData_base/fonts/jetbrains-mono-nl-regular.ttf"
  };
  gMonoFont = nullptr;
  for (const char *path : monoPaths) {
    if (add_font_if_present(io, path, 14.0f, &gMonoFont)) break;
  }
  if (!gMonoFont) gMonoFont = sans;
}

ImFont *mono_font()
{
  return gMonoFont ? gMonoFont : ImGui::GetFont();
}

void apply_style(float dpiScale)
{
  ImGui::StyleColorsDark();
  ImGuiStyle &style = ImGui::GetStyle();
  style.WindowRounding = 6.0f;
  style.ChildRounding = 5.0f;
  style.FrameRounding = 5.0f;
  style.PopupRounding = 6.0f;
  style.GrabRounding = 4.0f;
  style.TabRounding = 5.0f;
  style.ScrollbarRounding = 5.0f;
  style.WindowBorderSize = 1.0f;
  style.ChildBorderSize = 1.0f;
  style.FrameBorderSize = 0.0f;
  style.PopupBorderSize = 1.0f;
  style.WindowPadding = ImVec2(12.0f, 10.0f);
  style.FramePadding = ImVec2(9.0f, 6.0f);
  style.ItemSpacing = ImVec2(8.0f, 7.0f);
  style.ItemInnerSpacing = ImVec2(7.0f, 5.0f);
  style.IndentSpacing = 18.0f;
  style.CellPadding = ImVec2(8.0f, 6.0f);
  style.ScrollbarSize = 12.0f;

  const ImVec4 &window = kTokens.windowBg;
  const ImVec4 &panel = kTokens.panelBg;
  const ImVec4 &raised = kTokens.elevatedBg;
  const ImVec4 &accent = kTokens.accent;
  const ImVec4 &soft = kTokens.accentSoft;
  style.Colors[ImGuiCol_Text] = kTokens.text;
  style.Colors[ImGuiCol_TextDisabled] = kTokens.mutedText;
  style.Colors[ImGuiCol_WindowBg] = window;
  style.Colors[ImGuiCol_ChildBg] = panel;
  style.Colors[ImGuiCol_PopupBg] = raised;
  style.Colors[ImGuiCol_Border] = kTokens.border;
  style.Colors[ImGuiCol_FrameBg] = kTokens.elevatedBg;
  style.Colors[ImGuiCol_FrameBgHovered] = ImVec4(0.145f, 0.145f, 0.145f, 1.0f);
  style.Colors[ImGuiCol_FrameBgActive] = soft;
  style.Colors[ImGuiCol_TitleBg] = panel;
  style.Colors[ImGuiCol_TitleBgActive] = raised;
  style.Colors[ImGuiCol_MenuBarBg] = panel;
  style.Colors[ImGuiCol_ScrollbarBg] = window;
  style.Colors[ImGuiCol_ScrollbarGrab] = ImVec4(0.235f, 0.235f, 0.235f, 1.0f);
  style.Colors[ImGuiCol_CheckMark] = accent;
  style.Colors[ImGuiCol_SliderGrab] = accent;
  style.Colors[ImGuiCol_SliderGrabActive] = ImVec4(0.360f, 0.620f, 0.890f, 1.0f);
  style.Colors[ImGuiCol_Button] = raised;
  style.Colors[ImGuiCol_ButtonHovered] = ImVec4(0.180f, 0.180f, 0.180f, 1.0f);
  style.Colors[ImGuiCol_ButtonActive] = soft;
  style.Colors[ImGuiCol_Header] = soft;
  style.Colors[ImGuiCol_HeaderHovered] = ImVec4(0.230f, 0.300f, 0.380f, 0.55f);
  style.Colors[ImGuiCol_HeaderActive] = soft;
  style.Colors[ImGuiCol_Separator] = kTokens.border;
  style.Colors[ImGuiCol_SeparatorHovered] = accent;
  style.Colors[ImGuiCol_SeparatorActive] = accent;
  style.Colors[ImGuiCol_ResizeGrip] = soft;
  style.Colors[ImGuiCol_ResizeGripHovered] = accent;
  style.Colors[ImGuiCol_Tab] = panel;
  style.Colors[ImGuiCol_TabHovered] = soft;
  style.Colors[ImGuiCol_TabSelected] = raised;
  style.Colors[ImGuiCol_DockingEmptyBg] = window;
  style.ScaleAllSizes(std::max(1.0f, dpiScale));
  style.FontScaleDpi = std::max(1.0f, dpiScale);
}

bool pill_tab(const char *label, bool active)
{
  ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 10.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(10.0f, 5.0f));
  if (active) {
    ImGui::PushStyleColor(ImGuiCol_Button, kTokens.accentSoft);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, kTokens.accentSoft);
    ImGui::PushStyleColor(ImGuiCol_Text, kTokens.text);
  } else {
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(1, 1, 1, 0.06f));
    ImGui::PushStyleColor(ImGuiCol_Text, kTokens.mutedText);
  }
  bool pressed = ImGui::Button(label);
  ImGui::PopStyleColor(3);
  ImGui::PopStyleVar(2);
  return pressed;
}

void card_header(const char *title, const char *subtitle)
{
  ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 10.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(10.0f, 5.0f));
  pill_tab(title, true);
  ImGui::PopStyleVar(2);
  if (subtitle) {
    ImGui::SameLine();
    ImGui::TextDisabled("%s", subtitle);
  }
  ImGui::Spacing();
}

} // namespace StudioTheme
