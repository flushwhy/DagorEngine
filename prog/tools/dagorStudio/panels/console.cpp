#include "editor_app.h"
#include "viewport_helpers.h"
#include "ui_theme.h"

void draw_console_panel(EditorApp &app)
{
  ImGui::PushStyleColor(ImGuiCol_WindowBg, StudioTheme::tokens().panelBg);
  ImGui::Begin("Output Log", nullptr, main_panel_window_flags(app.layoutUnlocked));
  StudioTheme::card_header("Output Log", "Diagnostics and activity");
  static bool autoScroll = true;
  ImGui::Checkbox("Auto-scroll", &autoScroll);
  ImGui::SameLine();
  if (ImGui::BeginTabBar("console_tabs", ImGuiTabBarFlags_None)) {
    auto dump = [&](const char *id, std::vector<std::string> &lines) {
      if (!ImGui::BeginTabItem(id)) return;
      if (ImGui::SmallButton("Clear")) lines.clear();
      ImGui::Separator();
      ImGui::BeginChild(id, ImVec2(0, 0), false, ImGuiWindowFlags_HorizontalScrollbar);
      for (const std::string &line : lines) ImGui::TextUnformatted(line.c_str());
      if (autoScroll && ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 8.0f)
        ImGui::SetScrollHereY(1.0f);
      ImGui::EndChild();
      ImGui::EndTabItem();
    };
    dump("Console", app.logs);
    dump("Output", app.outputLogs);
    dump("Asset Log", app.assetLogs);
    ImGui::EndTabBar();
  }
  ImGui::End();
  ImGui::PopStyleColor();
}
