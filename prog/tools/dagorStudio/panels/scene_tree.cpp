#include "editor_app.h"

#include <cstdio>
#include <vector>

static const char *kTypes[] = {"Node", "Box", "Plane", "Sphere", "Capsule", "Light", "Camera", "Group"};

static void draw_node(EditorApp &app, int id, int depth)
{
  Node *n = app.doc.find(id);
  if (!n) return;
  bool isRoot = id == 1;
  ImGui::PushID(id);

  std::vector<int> children;
  for (const Node &c : app.doc.nodes)
    if (c.parent == id && c.id != id) children.push_back(c.id);

  ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth;
  if (app.selected == id) flags |= ImGuiTreeNodeFlags_Selected;
  if (children.empty()) flags |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;
  if (isRoot) flags |= ImGuiTreeNodeFlags_DefaultOpen;

  static char renameBuf[128];
  static int renameId = 0;
  if (app.renameSelected && app.selected == id) {
    if (renameId != id) {
      std::snprintf(renameBuf, sizeof(renameBuf), "%s", n->name.c_str());
      renameId = id;
    }
    bool done = ImGui::InputText("##rename", renameBuf, sizeof(renameBuf),
                                 ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
    if (done || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
      if (done) {
        app.snapshot();
        n->name = renameBuf;
      }
      app.renameSelected = false;
      renameId = 0;
    }
  } else {
    bool open = ImGui::TreeNodeEx(n->name.c_str(), flags);
    if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen()) app.selected = id;

    if (ImGui::BeginDragDropSource()) {
      ImGui::SetDragDropPayload("DAGOR_NODE", &id, sizeof(id));
      ImGui::TextUnformatted(n->name.c_str());
      ImGui::EndDragDropSource();
    }
    if (ImGui::BeginDragDropTarget()) {
      if (const ImGuiPayload *p = ImGui::AcceptDragDropPayload("DAGOR_NODE")) {
        int dragged = *(const int *)p->Data;
        if (dragged != id) {
          app.snapshot();
          if (app.doc.set_parent(dragged, id))
            app.log("reparented node %d under %d", dragged, id);
          else
            app.doc.undoStack.pop_back();
        }
      }
      ImGui::EndDragDropTarget();
    }

    ImGui::SameLine();
    if (ImGui::SmallButton(n->visible ? "V" : "-")) {
      app.snapshot();
      n->visible = !n->visible;
    }
    if (open && !children.empty()) {
      for (int c : children) draw_node(app, c, depth + 1);
      ImGui::TreePop();
    }
  }
  ImGui::PopID();
  (void)depth;
}

void draw_scene_tree_panel(EditorApp &app)
{
  ImGui::Begin("Scene Tree", nullptr, ImGuiWindowFlags_NoCollapse);

  bool environmentSelected = app.selected == 0;
  if (environmentSelected) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.22f, 0.38f, 0.30f, 1));
  if (ImGui::Button("Environment / Lighting", ImVec2(-1, 0))) app.selected = 0;
  if (environmentSelected) ImGui::PopStyleColor();
  ImGui::Separator();

  static int type = 1;
  ImGui::SetNextItemWidth(-70);
  ImGui::Combo("##newtype", &type, kTypes, IM_ARRAYSIZE(kTypes));
  ImGui::SameLine();
  if (ImGui::Button("Add")) {
    app.snapshot();
    app.selected = app.doc.add_node(kTypes[type], kTypes[type], app.selected > 0 ? app.selected : 1);
    app.log("added %s node", kTypes[type]);
  }
  if (ImGui::Button("Del")) {
    if (app.selected > 1) {
      app.snapshot();
      app.doc.remove_node(app.selected);
      app.selected = 1;
      app.log("deleted node");
    } else {
      app.log("cannot delete Root");
    }
  }
  ImGui::SameLine();
  if (ImGui::Button("Rename")) app.renameSelected = app.selected > 0;
  ImGui::Separator();

  for (const Node &n : app.doc.nodes)
    if (n.parent == 0 || app.doc.find(n.parent) == nullptr) draw_node(app, n.id, 0);

  ImGui::Separator();
  ImGui::TextDisabled("drag a node onto another to reparent");
  ImGui::TextDisabled("F2 rename  |  Del delete");
  ImGui::End();
}
