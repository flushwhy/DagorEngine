#pragma once

#include "scene_doc.h"
#include "gltf_loader.h"
#include "play_session.h"
#include <imgui.h>

#include <string>
#include <vector>

enum class Workspace { Scene, Landscape, Animation };
enum class TransformMode { Select, Translate, Rotate, Scale };
enum class CameraPreset { Perspective, Isometric, Top, Front, Side };
enum class ShadingMode { Lit, Unlit, Wireframe, MatCap };
enum class MatCapPreset { StudioClay, CoolSlate, WarmTerracotta, AgedBrass };
enum class BrushKind { Raise, Lower, Smooth, Flatten, PaintLayer };

struct EditorCamera {
  float yaw = 0.7f;
  float pitch = 0.55f;
  float dist = 24.0f;
  bool topDown = false;
  CameraPreset preset = CameraPreset::Perspective;
  float flySpeed = 8.0f;
  float fov = 53.0f;
  float target[3] = {0, 0, 0};
};

struct EditorApp {
  SceneDoc doc;
  Workspace workspace = Workspace::Scene;
  TransformMode transform = TransformMode::Select;
  int selected = 1;
  bool renameSelected = false;
  bool showInspectorFallback = false;
  bool rightRailOpen = true;
  bool showGrid = true;
  bool assetDrawerOpen = true;
  bool outputDrawerOpen = false;
  bool layoutUnlocked = false;
  float horizontalSplitRatio = 0.76f;
  float rightColumnSplitRatio = 0.50f;
  float outputDrawerHeightRatio = 0.24f;
  bool perspectiveView = true;
  ShadingMode shading = ShadingMode::MatCap;
  MatCapPreset matcapPreset = MatCapPreset::StudioClay;
  bool sceneDirty = false;
  char outlinerFilter[128] = "";
  bool contextInspectorOpen = false;
  bool contextInspectorPinned = false;
  bool quickContextOpen = false;
  bool contextPopupHovered = false;
  int contextOpenedFrame = -1;
  bool contextPositionInitialized = false;
  ImVec2 contextAnchor{};
  ImVec2 contextPosition{};
  ImVec2 contextSize{360.0f, 440.0f};
  ImVec2 viewportMin{};
  ImVec2 viewportMax{};
  bool smokeTest = false;
  bool playing = false;
  PlaySession playSession;
  SceneDoc playSnapshot;
  EditorCamera playCameraSnapshot;
  int playSelectedSnapshot = 1;
  bool playDirtySnapshot = false;
  TransformMode playTransformSnapshot = TransformMode::Select;
  Workspace playWorkspaceSnapshot = Workspace::Scene;
  bool playContextOpenSnapshot = false;
  bool playContextPinnedSnapshot = false;
  bool playQuickContextSnapshot = false;

  std::string projectDir = "templates/minimal_workspace";
  std::string fsDir = "templates/minimal_workspace";
  std::vector<std::string> fsBackHistory;
  char scenePath[260] = "templates/minimal_workspace/scene.json";
  std::string selectedBlkPath;
  std::string selectedGltfPath;
  GltfModel gltfPreview;
  std::string gltfPreviewError;
  DataBlockDocument blkPreview;
  std::string blkPreviewError;

  std::vector<std::string> logs;
  std::vector<std::string> assetLogs;
  std::string latestLog;

  EditorCamera cam;

  static constexpr int HM_SIZE = 64;
  BrushKind brush = BrushKind::Raise;
  float brushRadius = 6.0f;
  float brushStrength = 0.35f;
  float brushFalloff = 1.4f;
  float flattenTarget = 0.5f;
  float animTime = 0.0f;
  float animSpeed = 1.0f;
  bool animPlaying = false;
  bool animationPreview = false;
  bool terrainWire = false;
  bool gridSnap = true;
  float gridStep = 1.0f;

  EditorApp() { doc.reset(); }
  Node preview_node(const Node &node) const;
  Node preview_node_at(const Node &node, float time) const;
  void advance_animation(float dt);

  void log(const char *fmt, ...);
  void asset_log(const char *fmt, ...);
  void new_scene();
  void snapshot();
  void set_camera_preset(CameraPreset preset);
  void undo();
  void redo();
  void open_scene(const std::string &file);
  void save_scene(const std::string &file);
  void reset_height();
  void apply_brush(int cx, int cy);
  void launch_game();
  void start_play();
  void stop_play();
  void advance_play(const PlayInput &input, float frameSeconds);
};

// Panels (each lives in its own small file).
void draw_top_bar(EditorApp &app);
void draw_scene_tree_panel(EditorApp &app);
void draw_inspector_panel(EditorApp &app);
void draw_contextual_inspector(EditorApp &app);
void draw_filesystem_panel(EditorApp &app);
void draw_viewport_toolbar(EditorApp &app);
void draw_viewport_panel(EditorApp &app);
void draw_viewport_canvas(EditorApp &app, bool landscape);
void draw_viewport_context_inspector(EditorApp &app);
void draw_quick_context(EditorApp &app);
void draw_landscape_panel(EditorApp &app);
void draw_animation_panel(EditorApp &app);
void draw_console_panel(EditorApp &app);

int run_editor(EditorApp &app, int argc, char **argv);
int editor_self_test();
