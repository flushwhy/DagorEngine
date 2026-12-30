#include "editor_app.h"
#include <algorithm>
#include <cmath>

void draw_animation_panel(EditorApp &app)
{
  ImGui::Begin("Animation", nullptr, ImGuiWindowFlags_NoCollapse);
  float duration = app.doc.duration;
  int fps = app.doc.fps;
  ImGui::SetNextItemWidth(90);
  bool durationChanged = ImGui::DragFloat("Duration", &duration, 0.02f, 0.01f, 60, "%.2fs");
  if (ImGui::IsItemActivated()) app.snapshot();
  if (durationChanged) {
    app.doc.duration = std::max(0.01f, duration);
    app.animTime = std::min(app.animTime, app.doc.duration);
  }
  ImGui::SameLine();
  ImGui::SetNextItemWidth(70);
  bool fpsChanged = ImGui::DragInt("FPS", &fps, 0.2f, 1, 120);
  if (ImGui::IsItemActivated()) app.snapshot();
  if (fpsChanged) app.doc.fps = fps;
  ImGui::SameLine();
  ImGui::Text("Time %.2fs", app.animTime);
  app.animationPreview = true;
  if (ImGui::SliderFloat("##scrub", &app.animTime, 0, app.doc.duration, "%.3f s"))
    app.animPlaying = false;
  Node *node = app.doc.find(app.selected);
  const char *names[] = {"Position", "Rotation", "Scale"};
  int &selectedTrack = app.timelineTrack, &selectedKey = app.timelineKey;
  static int dragTrack = -1, dragKey = -1;
  if (app.timelineNode != app.selected) {
    selectedTrack = 0; selectedKey = -1; dragTrack = dragKey = -1; app.timelineNode = app.selected;
  }
  ImGui::SameLine();
  ImGui::Checkbox("Onion skin", &app.onionSkin);
  if (node) {
    ImGui::Text("Node: %s", node->name.c_str());
    ImGui::SameLine();
    if (ImGui::SmallButton("Add key")) {
      app.snapshot();
      auto &keys = node->keys[selectedTrack];
      float *v = selectedTrack == 0 ? node->pos : selectedTrack == 1 ? node->rot : node->scale;
      Keyframe k{app.animTime, {v[0], v[1], v[2]}};
      auto it = std::find_if(keys.begin(), keys.end(), [&](const Keyframe &x) { return std::fabs(x.time-k.time)<0.0001f; });
      if (it == keys.end()) keys.push_back(k); else *it = k;
      std::sort(keys.begin(), keys.end(), [](auto &a, auto &b) { return a.time < b.time; });
      selectedKey = -1;
    }
    ImGui::SameLine();
    if (ImGui::SmallButton("Delete key") && selectedKey >= 0 && selectedKey < (int)node->keys[selectedTrack].size()) {
      app.snapshot(); node->keys[selectedTrack].erase(node->keys[selectedTrack].begin()+selectedKey); selectedKey = -1;
    }
    for (int t = 0; t < 3; ++t) {
      ImGui::PushID(t);
      float rowStart = ImGui::GetCursorPosX();
      ImGui::TextUnformatted(names[t]); ImGui::SameLine();
      ImGui::SetCursorPosX(rowStart + 90 * ImGui::GetFontSize() / 15);
      ImVec2 p = ImGui::GetCursorScreenPos();
      float w = std::max(30.0f, ImGui::GetContentRegionAvail().x);
      ImGui::InvisibleButton("lane", ImVec2(w, 20));
      bool hover = ImGui::IsItemHovered(), held = ImGui::IsItemActive();
      ImDrawList *dl = ImGui::GetWindowDrawList();
      dl->AddRectFilled(p, {p.x+w,p.y+20}, IM_COL32(42,48,54,255));
      auto &keys = node->keys[t];
      if (ImGui::IsItemClicked()) {
        selectedTrack=t; selectedKey=-1;
        float best=9;
        for (int k=0;k<(int)keys.size();++k) {
          float d=std::fabs(ImGui::GetMousePos().x-(p.x+keys[k].time/app.doc.duration*w));
          if (d<best) { best=d; selectedKey=k; }
        }
        if (selectedKey>=0) { app.select_key(t, selectedKey); dragTrack=t; dragKey=selectedKey; }
        else { app.animTime=std::clamp((ImGui::GetMousePos().x-p.x)/w*app.doc.duration,0.0f,app.doc.duration); app.animPlaying=false; }
      }
      if (held && dragTrack==t && dragKey>=0 && dragKey<(int)keys.size()) {
        float time=std::clamp((ImGui::GetMousePos().x-p.x)/w*app.doc.duration,0.0f,app.doc.duration);
        keys[dragKey].time=std::round(time*app.doc.fps)/app.doc.fps;
        app.animTime=keys[dragKey].time; app.animPlaying=false;
      }
      if (!ImGui::IsMouseDown(ImGuiMouseButton_Left) && dragTrack==t) {
        std::sort(keys.begin(),keys.end(),[](auto &a,auto &b){return a.time<b.time;});
        dragTrack=dragKey=-1;
        selectedKey=-1;
        for (int k=0;k<(int)keys.size();++k) if (std::fabs(keys[k].time-app.animTime)<0.0001f) selectedKey=k;
      }
      for (int k=0;k<(int)keys.size();++k) {
        float x=p.x+keys[k].time/app.doc.duration*w, y=p.y+10;
        ImU32 col=t==selectedTrack && k==selectedKey ? IM_COL32(255,240,150,255) : IM_COL32(230,180,80,255);
        dl->AddQuadFilled({x,y-6},{x+6,y},{x,y+6},{x-6,y},col);
      }
      float x=p.x+app.animTime/app.doc.duration*w;
      dl->AddLine({x,p.y},{x,p.y+20},IM_COL32(100,220,240,255),2);
      (void)hover;
      ImGui::PopID();
    }
  } else ImGui::TextDisabled("Select a node to edit tracks");
  static char eventName[80] = "Event";
  ImGui::SetNextItemWidth(120);
  ImGui::InputText("##event", eventName, sizeof(eventName));
  ImGui::SameLine();
  if (ImGui::SmallButton("Add notify") && eventName[0]) {
    app.snapshot(); app.doc.events.push_back({app.animTime,eventName});
  }
  ImGui::SameLine();
  static int selectedEvent=-1;
  if (ImGui::SmallButton("Delete notify") && selectedEvent>=0 && selectedEvent<(int)app.doc.events.size()) {
    app.snapshot(); app.doc.events.erase(app.doc.events.begin()+selectedEvent); selectedEvent=-1;
  }
  float rowStart = ImGui::GetCursorPosX();
  ImGui::TextUnformatted("Event"); ImGui::SameLine();
  ImGui::SetCursorPosX(rowStart + 90 * ImGui::GetFontSize() / 15);
  ImVec2 p=ImGui::GetCursorScreenPos();
  float w=std::max(30.0f,ImGui::GetContentRegionAvail().x);
  ImGui::InvisibleButton("notify_lane",ImVec2(w,24));
  ImDrawList *dl=ImGui::GetWindowDrawList();
  dl->AddRectFilled(p,{p.x+w,p.y+24},IM_COL32(42,48,54,255));
  float playX=p.x+app.animTime/app.doc.duration*w;
  dl->AddLine({playX,p.y},{playX,p.y+24},IM_COL32(100,220,240,255),2);
  for (int i=0;i<(int)app.doc.events.size();++i) {
    const auto &e=app.doc.events[i];
    float x=p.x+e.time/app.doc.duration*w;
    dl->AddLine({x,p.y+2},{x,p.y+22},i==selectedEvent?IM_COL32(255,220,130,255):IM_COL32(180,120,230,255),3);
    dl->AddText({x+3,p.y+4},IM_COL32(220,210,235,255),e.name.c_str());
    if (ImGui::IsItemClicked() && std::fabs(ImGui::GetMousePos().x-x)<8) {
      selectedEvent=i; app.animTime=e.time; app.animPlaying=false;
    }
  }
  ImGui::Separator();
  draw_viewport_canvas(app,false);
  ImGui::End();
}
