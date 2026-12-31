#include "editor_app.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <string>
#include <vector>

static bool matches_filter(const Node &node, const char *filter)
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

static bool has_matching_child(const EditorApp &app, int parent, const char *filter)
{
  for (const Node &node : app.doc.nodes) {
    if (node.parent != parent) continue;
    if (matches_filter(node, filter) || has_matching_child(app, node.id, filter)) return true;
  }
  return false;
}

static void draw_node(EditorApp &app, int id, int depth)
{
  Node *node = app.doc.find(id);
  if (!node || (!matches_filter(*node, app.outlinerFilter) &&
                !has_matching_child(app, id, app.outlinerFilter))) return;

  ImGui::PushID(id);
  std::vector<int> children;
  for (const Node &child : app.doc.nodes)
    if (child.parent == id && child.id != id) children.push_back(child.id);

  ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow |
      ImGuiTreeNodeFlags_SpanAvailWidth;
  if (app.selected == id) flags |= ImGuiTreeNodeFlags_Selected;
  if (children.empty()) flags |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;
  if (id == 1 || app.outlinerFilter[0]) flags |= ImGuiTreeNodeFlags_DefaultOpen;

  bool open = ImGui::TreeNodeEx((node->name + "##node").c_str(), flags);
  if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen()) {
    app.selected = id;
    app.contextInspectorOpen = true;
    if (!app.contextInspectorPinned) app.contextPositionInitialized = false;
  }
  ImGui::SameLine(ImGui::GetWindowWidth() - 108.0f);
  ImGui::TextDisabled("%s", node->type.c_str());
  ImGui::SameLine(ImGui::GetWindowWidth() - 32.0f);
  if (ImGui::SmallButton(node->visible ? "◉" : "○")) {
    app.snapshot();
    node->visible = !node->visible;
  }

  if (open && !children.empty()) {
    for (int child : children) draw_node(app, child, depth + 1);
    ImGui::TreePop();
  }
  ImGui::PopID();
  (void)depth;
}

void draw_scene_tree_panel(EditorApp &app)
{
  ImGui::Begin("Outliner", nullptr, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoDocking);
  if (!app.rightRailOpen) {
    if (ImGui::Button("+", ImVec2(-1, 0))) app.rightRailOpen = true;
    ImGui::End();
    return;
  }

  if (app.selected == 0) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.22f, 0.38f, 0.30f, 1));
  if (ImGui::Button("Environment / Lighting", ImVec2(-1, 0))) {
    app.selected = 0;
    app.contextInspectorOpen = true;
    if (!app.contextInspectorPinned) app.contextPositionInitialized = false;
  }
  if (app.selected == 0) ImGui::PopStyleColor();

  ImGui::SetNextItemWidth(-1.0f);
  ImGui::InputTextWithHint("##outliner_filter", "Search scene...", app.outlinerFilter,
                           sizeof(app.outlinerFilter));
  ImGui::Separator();
  ImGui::Columns(2, "outliner_columns", false);
  ImGui::TextDisabled("Item Label");
  ImGui::NextColumn();
  ImGui::TextDisabled("Type");
  ImGui::NextColumn();
  ImGui::Columns(1);
  ImGui::Separator();
  ImGui::BeginChild("outliner_nodes", ImVec2(0, -82), false);
  int objectCount = 0;
  for (const Node &node : app.doc.nodes) {
    if (node.id != 1) ++objectCount;
    if (node.parent == 0 || app.doc.find(node.parent) == nullptr)
      draw_node(app, node.id, 0);
  }

  if (objectCount == 0) {
    ImGui::Spacing();
    ImGui::Spacing();
    ImGui::TextDisabled("No objects in this scene");
    ImGui::TextWrapped("Use + Add in the main toolbar to place your first object.");
  }
  ImGui::EndChild();

  ImGui::TextDisabled("%d objects  |  %d selected", objectCount,
                      app.selected > 0 ? 1 : 0);
  ImGui::SameLine();
  if (ImGui::SmallButton("Rename")) app.renameSelected = app.selected > 0;
  ImGui::SameLine();
  if (ImGui::SmallButton("Delete") && app.selected > 1) {
    app.snapshot();
    app.doc.remove_node(app.selected);
    app.selected = 1;
    app.contextInspectorOpen = false;
    app.log("deleted node");
  }
  ImGui::End();
}
