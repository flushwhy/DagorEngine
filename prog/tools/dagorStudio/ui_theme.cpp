#include "ui_theme.h"

#include <algorithm>
#include <filesystem>

namespace StudioTheme {
namespace {

const DesignTokens kTokens = {
  {0.075f, 0.086f, 0.105f, 1.0f}, // window
  {0.095f, 0.110f, 0.132f, 1.0f}, // panel
  {0.125f, 0.145f, 0.172f, 1.0f}, // elevated
  {0.205f, 0.235f, 0.270f, 1.0f}, // hairline
  {0.885f, 0.910f, 0.940f, 1.0f}, // text
  {0.535f, 0.585f, 0.645f, 1.0f}, // muted
  {0.365f, 0.620f, 0.755f, 1.0f}, // steel blue
  {0.185f, 0.330f, 0.405f, 0.72f} // selected fill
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
      kTokens.elevatedBg.x > kTokens.panelBg.x && kTokens.accent.w > 0.0f &&
      kTokens.border.w > 0.0f;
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
  style.Colors[ImGuiCol_FrameBg] = raised;
  style.Colors[ImGuiCol_FrameBgHovered] = ImVec4(0.165f, 0.195f, 0.230f, 1.0f);
  style.Colors[ImGuiCol_FrameBgActive] = soft;
  style.Colors[ImGuiCol_TitleBg] = panel;
  style.Colors[ImGuiCol_TitleBgActive] = raised;
  style.Colors[ImGuiCol_MenuBarBg] = panel;
  style.Colors[ImGuiCol_ScrollbarBg] = window;
  style.Colors[ImGuiCol_ScrollbarGrab] = ImVec4(0.245f, 0.285f, 0.330f, 1.0f);
  style.Colors[ImGuiCol_CheckMark] = accent;
  style.Colors[ImGuiCol_SliderGrab] = accent;
  style.Colors[ImGuiCol_SliderGrabActive] = ImVec4(0.470f, 0.710f, 0.835f, 1.0f);
  style.Colors[ImGuiCol_Button] = raised;
  style.Colors[ImGuiCol_ButtonHovered] = ImVec4(0.205f, 0.255f, 0.300f, 1.0f);
  style.Colors[ImGuiCol_ButtonActive] = soft;
  style.Colors[ImGuiCol_Header] = soft;
  style.Colors[ImGuiCol_HeaderHovered] = ImVec4(0.205f, 0.285f, 0.340f, 0.82f);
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

} // namespace StudioTheme
