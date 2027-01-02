#include "editor_app.h"
#include "ui_theme.h"
#include "viewport_helpers.h"

#include <algorithm>
#include <cctype>
#include <string>
#include <vector>

namespace {

constexpr float kRowHeight = 25.0f;
constexpr float kIndentWidth = 18.0f;

bool matches_filter(const Node &node, const char *filter)
{
  if (!filter[0]) return true;
  std::string name = node.name + " " + node.type;
  std::string query = filter;
  std::transform(name.begin(), name.end(), name.begin(),
      [](unsigned char value) { return (char)std::tolower(value); });
  std::transform(query.begin(), query.end(), query.begin(),
      [](unsigned char value) { return (char)std::tolower(value); });
  return name.find(query) != std::string::npos;
}

bool has_matching_child(const EditorApp &app, int parent, const char *filter)
{
  for (const Node &node : app.doc.nodes) {
    if (node.parent != parent) continue;
    if (matches_filter(node, filter) || has_matching_child(app, node.id, filter))
      return true;
  }
  return false;
}

ImU32 color_u32(const ImVec4 &color)
{
  return ImGui::ColorConvertFloat4ToU32(color);
}

void draw_type_marker(ImDrawList *draw, ImVec2 center, const std::string &type)
{
  ImU32 color = IM_COL32(134, 217, 147, 255);
  if (type == "Light") color = IM_COL32(232, 184, 105, 255);
  else if (type == "Camera") color = IM_COL32(116, 190, 174, 255);
  else if (type == "Box" || type == "Mesh") color = IM_COL32(132, 166, 211, 255);

  if (type == "Light") {
    draw->AddCircle(center, 5.0f, color, 12, 1.5f);
    draw->AddCircleFilled(center, 2.0f, color);
  } else if (type == "Camera") {
    draw->AddRect(ImVec2(center.x - 5.0f, center.y - 3.5f),
        ImVec2(center.x + 3.0f, center.y + 3.5f), color, 1.5f, 0, 1.5f);
    draw->AddTriangleFilled(ImVec2(center.x + 3.0f, center.y - 2.0f),
        ImVec2(center.x + 7.0f, center.y), ImVec2(center.x + 3.0f, center.y + 2.0f), color);
  } else {
    draw->AddRectFilled(ImVec2(center.x - 4.5f, center.y - 4.5f),
        ImVec2(center.x + 4.5f, center.y + 4.5f), color, 2.0f);
  }
}

void draw_visibility_toggle(EditorApp &app, Node &node, int id, float rightEdge, float rowY)
{
  ImGui::SetCursorScreenPos(ImVec2(rightEdge - 28.0f, rowY));
  ImGui::PushID(id);
  ImGui::InvisibleButton("##visibility", ImVec2(22.0f, kRowHeight));
  bool hovered = ImGui::IsItemHovered();
  if (ImGui::IsItemClicked()) {
    app.snapshot();
    node.visible = !node.visible;
  }
  ImDrawList *draw = ImGui::GetWindowDrawList();
  ImVec2 center(rightEdge - 17.0f, ImGui::GetItemRectMin().y + kRowHeight * 0.5f);
  ImU32 tint = node.visible ? IM_COL32(153, 174, 194, 220)
                            : IM_COL32(92, 105, 120, 125);
  if (hovered) tint = IM_COL32(205, 220, 236, 255);
  draw->AddCircle(center, 4.0f, tint, 16, 1.3f);
  draw->AddCircleFilled(center, 1.8f, tint);
  ImGui::PopID();
}

void draw_node(EditorApp &app, int id, int depth)
{
  Node *node = app.doc.find(id);
  if (!node || (!matches_filter(*node, app.outlinerFilter) &&
      !has_matching_child(app, id, app.outlinerFilter))) return;

  std::vector<int> children;
  for (const Node &child : app.doc.nodes)
    if (child.parent == id && child.id != id) children.push_back(child.id);

  ImGui::PushID(id);
  float rowWidth = ImGui::GetContentRegionAvail().x;
  ImGui::InvisibleButton("##outliner_row", ImVec2(rowWidth, kRowHeight));
  bool hovered = ImGui::IsItemHovered();
  bool clicked = ImGui::IsItemClicked();
  bool doubleClicked = hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left);
  ImVec2 rowMin = ImGui::GetItemRectMin();
  ImVec2 rowMax = ImGui::GetItemRectMax();
  ImDrawList *draw = ImGui::GetWindowDrawList();
  const auto &theme = StudioTheme::tokens();
  bool selected = app.selected == id;
  bool open = ImGui::GetStateStorage()->GetBool(id, id == 1);
  if (app.outlinerFilter[0]) open = true;

  if (selected) {
    draw->AddRectFilled(rowMin, rowMax, color_u32(theme.accentSoft), 5.0f);
    draw->AddRectFilled(rowMin, ImVec2(rowMin.x + 3.0f, rowMax.y),
        color_u32(theme.accent), 2.0f);
  } else if (hovered) {
    draw->AddRectFilled(rowMin, rowMax, IM_COL32(255, 255, 255, 13), 5.0f);
  }

  for (int guide = 0; guide < depth; ++guide) {
    float x = rowMin.x + 10.0f + guide * kIndentWidth;
    draw->AddLine(ImVec2(x, rowMin.y), ImVec2(x, rowMax.y),
        IM_COL32(104, 123, 143, 48), 1.0f);
  }

  float arrowX = rowMin.x + 10.0f + depth * kIndentWidth;
  ImVec2 arrowCenter(arrowX + 4.0f, rowMin.y + kRowHeight * 0.5f);
  if (!children.empty()) {
    ImU32 arrowColor = IM_COL32(151, 169, 188, 220);
    if (open) {
      draw->AddTriangleFilled(ImVec2(arrowCenter.x - 3.0f, arrowCenter.y - 1.5f),
          ImVec2(arrowCenter.x + 3.0f, arrowCenter.y - 1.5f),
          ImVec2(arrowCenter.x, arrowCenter.y + 2.5f), arrowColor);
    } else {
      draw->AddTriangleFilled(ImVec2(arrowCenter.x - 1.5f, arrowCenter.y - 3.0f),
          ImVec2(arrowCenter.x - 1.5f, arrowCenter.y + 3.0f),
          ImVec2(arrowCenter.x + 2.5f, arrowCenter.y), arrowColor);
    }
  }

  float markerX = arrowX + 17.0f;
  draw_type_marker(draw, ImVec2(markerX, rowMin.y + kRowHeight * 0.5f), node->type);
  ImU32 labelColor = selected ? IM_COL32(238, 245, 252, 255) : color_u32(theme.text);
  if (!node->visible) labelColor = IM_COL32(125, 137, 151, 175);
  draw->AddText(ImVec2(markerX + 12.0f, rowMin.y + 5.0f), labelColor, node->name.c_str());

  if (clicked) {
    app.selected = id;
    if (double_click_target(doubleClicked, true, ImGui::GetIO().KeyAlt,
                            ImGui::GetIO().KeyShift) == DoubleClickTarget::Inspector) {
      app.contextAnchor = ImGui::GetMousePos();
      ImGuiViewport *viewport = ImGui::GetMainViewport();
      app.viewportMin = viewport->WorkPos;
      app.viewportMax = {viewport->WorkPos.x + viewport->WorkSize.x,
                         viewport->WorkPos.y + viewport->WorkSize.y};
      app.contextInspectorOpen = true;
      app.quickContextOpen = false;
      app.contextOpenedFrame = ImGui::GetFrameCount();
      if (!app.contextInspectorPinned) app.contextPositionInitialized = false;
    }
    if (!children.empty() && ImGui::GetIO().MousePos.x < arrowX + 12.0f) {
      open = !open;
      ImGui::GetStateStorage()->SetBool(id, open);
    }
  }

  draw_visibility_toggle(app, *node, id, rowMin.x + rowWidth, rowMin.y);
  ImGui::SetCursorScreenPos(ImVec2(rowMin.x, rowMax.y + 1.0f));
  ImGui::Dummy(ImVec2(rowWidth, 1.0f));
  if (!children.empty() && open) {
    for (int child : children) draw_node(app, child, depth + 1);
  }
  ImGui::PopID();
}

} // namespace

void draw_scene_tree_panel(EditorApp &app)
{
  ImGui::PushStyleColor(ImGuiCol_WindowBg, StudioTheme::tokens().panelBg);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14.0f, 10.0f));
  ImGui::Begin("Outliner", nullptr,
      main_panel_window_flags(app.layoutUnlocked) | ImGuiWindowFlags_NoTitleBar);
  StudioTheme::card_header("Outliner");
  if (!app.rightRailOpen) {
    if (ImGui::Button("+", ImVec2(-1, 0))) app.rightRailOpen = true;
    ImGui::End();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
    return;
  }

  bool hasFilter = app.outlinerFilter[0] != '\0';
  ImVec2 searchIcon = ImGui::GetCursorScreenPos();
  ImDrawList *searchDraw = ImGui::GetWindowDrawList();
  ImU32 searchTint = IM_COL32(128, 128, 128, 220);
  searchDraw->AddCircle(ImVec2(searchIcon.x + 7.0f, searchIcon.y + 9.0f), 4.0f,
      searchTint, 16, 1.4f);
  searchDraw->AddLine(ImVec2(searchIcon.x + 10.0f, searchIcon.y + 12.0f),
      ImVec2(searchIcon.x + 13.0f, searchIcon.y + 15.0f), searchTint, 1.4f);
  ImGui::Dummy(ImVec2(15.0f, 18.0f));
  ImGui::SameLine(0.0f, 5.0f);
  ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 32.0f - (hasFilter ? 30.0f : 0.0f));
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(9.0f, 7.0f));
  ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 6.0f);
  ImGui::InputTextWithHint("##outliner_filter", "Search objects...", app.outlinerFilter,
      sizeof(app.outlinerFilter));
  ImGui::PopStyleVar(2);
  ImGui::SameLine(0.0f, 4.0f);
  ImGui::PushStyleColor(ImGuiCol_Button, StudioTheme::tokens().accentSoft);
  ImGui::PushStyleColor(ImGuiCol_ButtonHovered, StudioTheme::tokens().accent);
  if (ImGui::SmallButton("+")) ImGui::OpenPopup("outliner_add");
  ImGui::PopStyleColor(2);
  if (ImGui::BeginPopup("outliner_add")) {
    const char *types[] = {"Box", "Sphere", "Light", "Camera", "Plane"};
    for (const char *type : types) {
      if (ImGui::MenuItem(type)) {
        app.snapshot();
        app.selected = app.doc.add_node(type, type);
        app.contextInspectorOpen = true;
        if (!app.contextInspectorPinned) app.contextPositionInitialized = false;
      }
    }
    ImGui::EndPopup();
  }
  if (hasFilter) {
    ImGui::SameLine(0.0f, 4.0f);
    if (ImGui::SmallButton("x")) app.outlinerFilter[0] = '\0';
  }
  ImGui::Spacing();

  ImGui::PushID("environment_row");
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(9.0f, 6.0f));
  if (app.selected == 0) ImGui::PushStyleColor(ImGuiCol_Button, StudioTheme::tokens().accentSoft);
  if (ImGui::Button("◈  Environment / Lighting", ImVec2(-1.0f, 0.0f))) {
    app.selected = 0;
    app.contextInspectorOpen = true;
    if (!app.contextInspectorPinned) app.contextPositionInitialized = false;
  }
  if (app.selected == 0) ImGui::PopStyleColor();
  ImGui::PopStyleVar();
  ImGui::PopID();
  ImGui::Spacing();

  ImGui::BeginChild("outliner_nodes", ImVec2(0, -42.0f), false,
      ImGuiWindowFlags_NoBackground);
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, 1.0f));
  int objectCount = 0;
  for (const Node &node : app.doc.nodes) {
    if (node.id != 1) ++objectCount;
    if (node.parent == 0 || app.doc.find(node.parent) == nullptr)
      draw_node(app, node.id, 0);
  }
  if (objectCount == 0) {
    ImGui::Dummy(ImVec2(1.0f, 10.0f));
    ImGui::TextDisabled("No objects yet");
    ImGui::TextWrapped("Use + Add to place the first object.");
  }
  ImGui::PopStyleVar();
  ImGui::EndChild();

  int selectedCount = app.selected > 0 ? 1 : 0;
  ImGui::Separator();
  ImGui::PushFont(StudioTheme::mono_font(), 0.0f);
  ImGui::TextDisabled("%d %s  ·  %d selected", objectCount,
      objectCount == 1 ? "object" : "objects", selectedCount);
  ImGui::PopFont();
  ImGui::SameLine(ImGui::GetWindowWidth() - 42.0f);
  if (ImGui::SmallButton("...")) ImGui::OpenPopup("outliner_actions");
  if (ImGui::BeginPopup("outliner_actions")) {
    if (ImGui::MenuItem("Rename", "F2")) app.renameSelected = app.selected > 0;
    if (ImGui::MenuItem("Delete", "Del", false, app.selected > 1)) {
      app.snapshot();
      app.doc.remove_node(app.selected);
      app.selected = 1;
      app.contextInspectorOpen = false;
      app.log("deleted node");
    }
    ImGui::EndPopup();
  }
  ImGui::End();
  ImGui::PopStyleVar();
  ImGui::PopStyleColor();
}
