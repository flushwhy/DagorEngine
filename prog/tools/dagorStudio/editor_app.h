#pragma once

#include "scene_doc.h"
#include <imgui.h>

#include <string>
#include <vector>

enum class Workspace { Scene, Landscape, Animation };
enum class TransformMode { Translate, Rotate, Scale };
enum class BrushKind { Raise, Lower, Smooth, Flatten, PaintLayer };

struct EditorCamera {
  float yaw = 0.7f;
  float pitch = 0.55f;
  float dist = 24.0f;
  bool topDown = false;
  float target[3] = {0, 0, 0};
};

struct EditorApp {
  SceneDoc doc;
  Workspace workspace = Workspace::Scene;
  TransformMode transform = TransformMode::Translate;
  int selected = 1;
  bool renameSelected = false;
  bool dockReady = false;
  bool smokeTest = false;

  std::string projectDir = "games/black_powder";
  std::string fsDir = "games/black_powder";
  char scenePath[260] = "games/black_powder/scene.json";
  char projectPath[260] = "games/black_powder";

  std::vector<std::string> logs;
  std::vector<std::string> outputLogs;
  std::vector<std::string> assetLogs;

  EditorCamera cam;

  static constexpr int HM_SIZE = 64;
  BrushKind brush = BrushKind::Raise;
  float brushRadius = 6.0f;
  float brushStrength = 0.35f;
  float brushFalloff = 1.4f;
  float flattenTarget = 0.5f;
  float animTime = 0.0f;
  bool animPlaying = false;
  bool animationPreview = false;
  bool terrainWire = false;
  bool gridSnap = true;
  float gridStep = 1.0f;
  bool onionSkin = true;
  int timelineNode = 0, timelineTrack = 0, timelineKey = -1;
  ImVec2 smokeKeyScreen{};

  EditorApp() { doc.reset(); }
  Node preview_node(const Node &node) const;
  Node preview_node_at(const Node &node, float time) const;
  void select_key(int track, int key);
  void set_position_key(int key, const std::array<float, 3> &position);
  void advance_animation(float dt);

  void log(const char *fmt, ...);
  void output(const char *fmt, ...);
  void asset_log(const char *fmt, ...);
  void new_scene();
  void snapshot();
  void undo();
  void redo();
  void open_scene(const std::string &file);
  void save_scene(const std::string &file);
  void reset_height();
  void apply_brush(int cx, int cy);
  void launch_game();
};

// Panels (each lives in its own small file).
void draw_top_bar(EditorApp &app);
void draw_scene_tree_panel(EditorApp &app);
void draw_inspector_panel(EditorApp &app);
void draw_filesystem_panel(EditorApp &app);
void draw_viewport_panel(EditorApp &app);
void draw_viewport_canvas(EditorApp &app, bool landscape);
void draw_landscape_panel(EditorApp &app);
void draw_animation_panel(EditorApp &app);
void draw_console_panel(EditorApp &app);

int run_editor(EditorApp &app, int argc, char **argv);
int editor_self_test();
