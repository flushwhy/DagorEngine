#include "editor_app.h"

void draw_console_panel(EditorApp &app)
{
  ImGui::Begin("Output Log", nullptr, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoDocking);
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
}
