#include "editor_app.h"
#include "gltf_loader.h"
#include <netImgui/nlohmann_json/json.hpp>
#include <cstring>
#include <fstream>
#include "plugin_registry.h"
#include "ui_theme.h"
#include "viewport_helpers.h"
#include "filesystem_navigation.h"
#include "city_walk_test.h"

#if defined(FLEEB_PLUGIN_ENET_ENABLED)
int fleeb_enet_plugin_self_test(int &checks, int &failed);
#endif
#if defined(FLEEB_PLUGIN_STEAMAUDIO_ENABLED)
int fleeb_steamaudio_plugin_self_test(int &checks, int &failed);
#endif
#if defined(FLEEB_PLUGIN_RIVE_ENABLED)
int fleeb_rive_plugin_self_test(int &checks, int &failed);
#endif

#include <debug/dag_assert.h>

// Standalone target links no Dagor kernel; a null handler keeps G_ASSERT a cheap no-op.
bool (*dgs_assertion_handler)(bool, const char *, int, const char *, const char *, const char *,
  const DagorSafeArg *, int) = nullptr;

#include <raylib.h>
#include <rlgl.h>
#include <imgui_internal.h>

#include <algorithm>
#include <cmath>
#include <chrono>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

static bool diag_enabled()
{
  const char *value = std::getenv("DAGOR_STUDIO_DIAG");
  return value && std::strcmp(value, "1") == 0;
}

//--------------------------------------------------------------- logging ----
static void log_v(std::vector<std::string> &dst, const char *fmt, va_list ap)
{
  char buf[1024];
  std::vsnprintf(buf, sizeof(buf), fmt, ap);
  dst.push_back(buf);
  if (dst.size() > 500) dst.erase(dst.begin());
}

void EditorApp::log(const char *fmt, ...)
{
  va_list ap;
  va_start(ap, fmt);
  log_v(logs, fmt, ap);
  latestLog = logs.back();
  va_end(ap);
}


void EditorApp::asset_log(const char *fmt, ...)
{
  va_list ap;
  va_start(ap, fmt);
  log_v(assetLogs, fmt, ap);
  latestLog = assetLogs.back();
  va_end(ap);
}

void EditorApp::new_scene()
{
  snapshot();
  SceneDoc fresh;
  fresh.reset();
  static_cast<SceneState &>(doc) = std::move(static_cast<SceneState &>(fresh));
  selected = 1;
  sceneDirty = true;
  animTime = 0;
  animPlaying = animationPreview = false;
  log("new scene");
}

void EditorApp::snapshot()
{
  doc.snapshot();
  sceneDirty = true;
}

void EditorApp::set_camera_preset(CameraPreset preset)
{
  cam.preset = preset;
  cam.topDown = preset == CameraPreset::Top;
  perspectiveView = preset == CameraPreset::Perspective;
  switch (preset) {
    case CameraPreset::Perspective:
      cam.yaw = 0.7f; cam.pitch = 0.55f; break;
    case CameraPreset::Isometric:
      cam.yaw = 0.785398f; cam.pitch = 0.61548f; break;
    case CameraPreset::Top:
      cam.yaw = 0.0f; cam.pitch = 1.570796f; break;
    case CameraPreset::Front:
      cam.yaw = 0.0f; cam.pitch = 0.12f; break;
    case CameraPreset::Side:
      cam.yaw = 1.570796f; cam.pitch = 0.12f; break;
  }
}

void EditorApp::undo()
{
  if (doc.undo_change()) log("undo");
  else log("nothing to undo");
  renameSelected = false;
}

void EditorApp::redo()
{
  if (doc.redo_change()) log("redo");
  else log("nothing to redo");
  renameSelected = false;
}

void EditorApp::open_scene(const std::string &file)
{
  std::string err;
  if (doc.load_json(file, &err)) {
    selected = doc.nodes.empty() ? 0 : doc.nodes[0].id;
    cam.topDown = doc.topDown;
    cam.preset = doc.topDown ? CameraPreset::Top : CameraPreset::Perspective;
    cam.dist = doc.viewDistance;
    if (std::strstr(file.c_str(), "city_walk_test") != nullptr) {
      cam.yaw = 0.0f;
      cam.pitch = 0.10f;
      cam.topDown = false;
    }
    shading = (ShadingMode)doc.shadingMode;
    matcapPreset = (MatCapPreset)doc.matcapPreset;
    for (int i = 0; i < 3; ++i) cam.target[i] = doc.viewTarget[i];
    animTime = 0;
    animPlaying = animationPreview = false;
    std::snprintf(scenePath, sizeof(scenePath), "%s", file.c_str());
    sceneDirty = false;
    log("opened %s (%d nodes)", file.c_str(), (int)doc.nodes.size());
  } else {
    log("open failed: %s", err.c_str());
  }
}

void EditorApp::save_scene(const std::string &file)
{
  if (playing) {
    log("save is disabled during Play; stop to save the editor scene");
    return;
  }
  std::string err;
  doc.shadingMode = (int)shading;
  doc.matcapPreset = (int)matcapPreset;
  doc.topDown = cam.topDown;
  doc.viewDistance = cam.dist;
  for (int i = 0; i < 3; ++i) doc.viewTarget[i] = cam.target[i];
  if (doc.save_json(file, &err)) {
    std::snprintf(scenePath, sizeof(scenePath), "%s", file.c_str());
    sceneDirty = false;
    log("saved %s", file.c_str());
  } else {
    log("save failed: %s", err.c_str());
  }
}

void EditorApp::reset_height()
{
  doc.height.assign(HM_SIZE * HM_SIZE, 0.5f);
  doc.layer.assign(HM_SIZE * HM_SIZE, 0.0f);
}

void EditorApp::apply_brush(int cx, int cy)
{
  if (doc.height.empty()) return;
  float r = std::max(1.0f, brushRadius);
  float step = brushStrength * 0.035f;
  for (int y = cy - (int)r; y <= cy + (int)r; ++y) {
    for (int x = cx - (int)r; x <= cx + (int)r; ++x) {
      if (x < 0 || y < 0 || x >= HM_SIZE || y >= HM_SIZE) continue;
      float dx = (float)(x - cx), dy = (float)(y - cy);
      float d = std::sqrt(dx * dx + dy * dy);
      if (d > r) continue;
      float w = std::pow(1.0f - d / r, std::max(0.1f, brushFalloff));
      float &h = doc.height[y * HM_SIZE + x];
      float &l = doc.layer[y * HM_SIZE + x];
      switch (brush) {
        case BrushKind::Raise: h += step * w; break;
        case BrushKind::Lower: h -= step * w; break;
        case BrushKind::Smooth: {
          float sum = 0;
          int n = 0;
          for (int oy = -1; oy <= 1; ++oy)
            for (int ox = -1; ox <= 1; ++ox) {
              int sx = std::clamp(x + ox, 0, HM_SIZE - 1);
              int sy = std::clamp(y + oy, 0, HM_SIZE - 1);
              sum += doc.height[sy * HM_SIZE + sx];
              ++n;
            }
          h += (sum / n - h) * 0.5f * w;
          break;
        }
        case BrushKind::Flatten: h += (flattenTarget - h) * 0.5f * w; break;
        case BrushKind::PaintLayer: l = std::clamp(l + step * w * 3.0f, 0.0f, 1.0f); break;
      }
      h = std::clamp(h, 0.0f, 1.0f);
    }
  }
}

Node EditorApp::preview_node(const Node &node) const
{
  return animationPreview ? preview_node_at(node, animTime) : node;
}

Node EditorApp::preview_node_at(const Node &node, float time) const
{
  Node result = node;
  float *values[] = {result.pos, result.rot, result.scale};
  for (int t = 0; t < 3; ++t) {
    const auto &keys = node.keys[t];
    if (keys.empty()) continue;
    const Keyframe *a = &keys.front(), *b = a;
    for (const auto &k : keys) {
      if (k.time <= time) a = &k;
      if (k.time >= time) { b = &k; break; }
      b = &k;
    }
    float f = b->time > a->time ? std::clamp((time - a->time) / (b->time - a->time), 0.0f, 1.0f) : 0.0f;
    for (int i = 0; i < 3; ++i) values[t][i] = a->value[i] + f * (b->value[i] - a->value[i]);
  }
  return result;
}

void EditorApp::advance_animation(float dt)
{
  if (!animPlaying || workspace != Workspace::Animation) return;
  animationPreview = true;
  float duration = std::max(0.01f, doc.duration);
  float old = animTime;
  float end = old + std::max(0.0f, dt) * std::max(0.0f, animSpeed);
  for (const auto &event : doc.events) {
    bool crossed = end < duration ? event.time > old && event.time <= end
      : event.time > old || event.time <= std::fmod(end, duration);
    if (crossed) log("Notify: %s (%.2fs)", event.name.c_str(), event.time);
  }
  animTime = advance_playback_time(old, dt, animSpeed, duration);
}

void EditorApp::launch_game()
{
  if (playing) stop_play();
  else start_play();
}

void EditorApp::start_play()
{
  if (playing) return;
  playSnapshot = doc;
  playCameraSnapshot = cam;
  playSelectedSnapshot = selected;
  playDirtySnapshot = sceneDirty;
  playTransformSnapshot = transform;
  playWorkspaceSnapshot = workspace;
  playContextOpenSnapshot = contextInspectorOpen;
  playContextPinnedSnapshot = contextInspectorPinned;
  playQuickContextSnapshot = quickContextOpen;

  doc.viewTarget = {cam.target[0], cam.target[1], cam.target[2]};
  playSession.start(doc, selected);
  playing = true;
  cam.dist = 7.0f;
  cam.pitch = 0.10f;
  transform = TransformMode::Select;
  workspace = Workspace::Scene;
  contextInspectorOpen = contextInspectorPinned = quickContextOpen = false;
  contextPositionInitialized = false;
  log("Play started%s", playSession.cameraFallback ? " (camera fallback)" : "");
#if defined(FLEEB_PLUGIN_ENET_ENABLED)
  log("Play plugin status: ENet available (compiled in; not activated)");
#endif
#if defined(FLEEB_PLUGIN_STEAMAUDIO_ENABLED)
  log("Play plugin status: Steam Audio available (compiled in; not activated)");
#endif
#if defined(FLEEB_PLUGIN_RIVE_ENABLED)
  log("Play plugin status: Rive available (compiled in; not activated)");
#endif
}

void EditorApp::stop_play()
{
  if (!playing) return;
  const float duration = playSession.elapsed;
  doc = playSnapshot;
  cam = playCameraSnapshot;
  selected = playSelectedSnapshot;
  sceneDirty = playDirtySnapshot;
  transform = playTransformSnapshot;
  workspace = playWorkspaceSnapshot;
  contextInspectorOpen = playContextOpenSnapshot;
  contextInspectorPinned = playContextPinnedSnapshot;
  quickContextOpen = playQuickContextSnapshot;
  playSession.active = false;
  playing = false;
  log("Play stopped after %.2fs", duration);
}

void EditorApp::advance_play(const PlayInput &input, float frameSeconds)
{
  if (!playing) return;
  const float dt = std::clamp(frameSeconds, 0.0f, 0.1f);
  playSession.step(doc, input, cam.yaw, dt);
  if (playSession.cameraFallback) {
    for (int axis = 0; axis < 3; ++axis) cam.target[axis] = doc.viewTarget[axis];
  } else if (const Node *player = doc.find(playSession.activeNode)) {
    cam.target[0] = player->pos[0]; cam.target[1] = player->pos[1] + 1.25f; cam.target[2] = player->pos[2];
  }
  playSession.frameTimeMs = dt * 1000.0f;
  if (dt > 0.0001f) {
    const float instantFps = 1.0f / dt;
    playSession.fps += (instantFps - playSession.fps) * 0.12f;
  }
}

//------------------------------------------------------------ imgui glue ----
static void update_textures(ImDrawData *dd)
{
  if (!dd || !dd->Textures) return;
  for (ImTextureData *tex : *dd->Textures) {
    if (tex->Status == ImTextureStatus_WantCreate) {
      unsigned int id = rlLoadTexture(tex->Pixels, tex->Width, tex->Height,
                                      PIXELFORMAT_UNCOMPRESSED_R8G8B8A8, 1);
      tex->SetTexID((ImTextureID)(intptr_t)id);
      tex->SetStatus(ImTextureStatus_OK);
    } else if (tex->Status == ImTextureStatus_WantUpdates) {
      rlUpdateTexture((unsigned int)(size_t)tex->TexID, 0, 0, tex->Width, tex->Height,
                      PIXELFORMAT_UNCOMPRESSED_R8G8B8A8, tex->Pixels);
      tex->SetStatus(ImTextureStatus_OK);
    } else if (tex->Status == ImTextureStatus_WantDestroy) {
      // OS reclaims the single font atlas at exit; no rlDeleteTextures in rlgl 4.
      tex->SetTexID(ImTextureID_Invalid);
      tex->SetStatus(ImTextureStatus_Destroyed);
    }
  }
}

struct KeyMap {
  int ray;
  ImGuiKey img;
};

static void feed_input()
{
  ImGuiIO &io = ImGui::GetIO();
  Vector2 rawMouse = GetMousePosition();
  ImVec2 mp(rawMouse.x, rawMouse.y);
  io.DisplaySize = ImVec2((float)GetScreenWidth(), (float)GetScreenHeight());
  int screenWidth = GetScreenWidth();
  int screenHeight = GetScreenHeight();
  int renderWidth = GetRenderWidth();
  int renderHeight = GetRenderHeight();
  if (screenWidth > 0 && screenHeight > 0 && renderWidth > 0 && renderHeight > 0) {
    io.DisplayFramebufferScale = ImVec2((float)renderWidth / (float)screenWidth,
                                         (float)renderHeight / (float)screenHeight);
  } else {
    io.DisplayFramebufferScale = ImVec2(1, 1);
  }
  io.DeltaTime = GetFrameTime();
  io.MousePos = mp;
  io.MouseDown[0] = IsMouseButtonDown(MOUSE_BUTTON_LEFT);
  io.MouseDown[1] = IsMouseButtonDown(MOUSE_BUTTON_RIGHT);
  io.MouseDown[2] = IsMouseButtonDown(MOUSE_BUTTON_MIDDLE);
  io.MouseWheel = GetMouseWheelMove();
  io.MouseWheelH = 0.0f;

  io.AddKeyEvent(ImGuiMod_Ctrl, IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL));
  io.AddKeyEvent(ImGuiMod_Shift, IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT));
  io.AddKeyEvent(ImGuiMod_Alt, IsKeyDown(KEY_LEFT_ALT) || IsKeyDown(KEY_RIGHT_ALT));
  io.AddKeyEvent(ImGuiMod_Super, IsKeyDown(KEY_LEFT_SUPER) || IsKeyDown(KEY_RIGHT_SUPER));

  static const KeyMap keys[] = {
      {KEY_A, ImGuiKey_A}, {KEY_B, ImGuiKey_B}, {KEY_C, ImGuiKey_C}, {KEY_D, ImGuiKey_D},
      {KEY_E, ImGuiKey_E}, {KEY_F, ImGuiKey_F}, {KEY_G, ImGuiKey_G}, {KEY_H, ImGuiKey_H},
      {KEY_I, ImGuiKey_I}, {KEY_J, ImGuiKey_J}, {KEY_K, ImGuiKey_K}, {KEY_L, ImGuiKey_L},
      {KEY_M, ImGuiKey_M}, {KEY_N, ImGuiKey_N}, {KEY_O, ImGuiKey_O}, {KEY_P, ImGuiKey_P},
      {KEY_Q, ImGuiKey_Q}, {KEY_R, ImGuiKey_R}, {KEY_S, ImGuiKey_S}, {KEY_T, ImGuiKey_T},
      {KEY_U, ImGuiKey_U}, {KEY_V, ImGuiKey_V}, {KEY_W, ImGuiKey_W}, {KEY_X, ImGuiKey_X},
      {KEY_Y, ImGuiKey_Y}, {KEY_Z, ImGuiKey_Z},
      {KEY_ZERO, ImGuiKey_0}, {KEY_ONE, ImGuiKey_1}, {KEY_TWO, ImGuiKey_2}, {KEY_THREE, ImGuiKey_3},
      {KEY_FOUR, ImGuiKey_4}, {KEY_FIVE, ImGuiKey_5}, {KEY_SIX, ImGuiKey_6}, {KEY_SEVEN, ImGuiKey_7},
      {KEY_EIGHT, ImGuiKey_8}, {KEY_NINE, ImGuiKey_9},
      {KEY_LEFT, ImGuiKey_LeftArrow}, {KEY_RIGHT, ImGuiKey_RightArrow},
      {KEY_UP, ImGuiKey_UpArrow}, {KEY_DOWN, ImGuiKey_DownArrow},
      {KEY_ENTER, ImGuiKey_Enter}, {KEY_KP_ENTER, ImGuiKey_Enter},
      {KEY_SPACE, ImGuiKey_Space}, {KEY_TAB, ImGuiKey_Tab},
      {KEY_BACKSPACE, ImGuiKey_Backspace}, {KEY_DELETE, ImGuiKey_Delete},
      {KEY_ESCAPE, ImGuiKey_Escape}, {KEY_HOME, ImGuiKey_Home}, {KEY_END, ImGuiKey_End},
      {KEY_PAGE_UP, ImGuiKey_PageUp}, {KEY_PAGE_DOWN, ImGuiKey_PageDown},
      {KEY_F1, ImGuiKey_F1}, {KEY_F2, ImGuiKey_F2}, {KEY_F3, ImGuiKey_F3},
      {KEY_F4, ImGuiKey_F4}, {KEY_F5, ImGuiKey_F5},
  };
  for (const KeyMap &k : keys)
    io.AddKeyEvent(k.img, IsKeyDown(k.ray));

  int c = GetCharPressed();
  while (c != 0) {
    io.AddInputCharacter((unsigned int)c);
    c = GetCharPressed();
  }
}

static void render_draw_data(ImDrawData *dd)
{
  if (!dd || !dd->Valid) return;
  static int renderDiag = 0;
  if (diag_enabled() && ++renderDiag <= 4) {
    std::printf("diag render start lists=%d\n", dd->CmdListsCount);
    fflush(stdout);
  }
  rlDrawRenderBatchActive();
  rlDisableDepthTest();
  rlDisableBackfaceCulling();
  const ImVec2 clipOff = dd->DisplayPos;
  const ImVec2 clipScale = dd->FramebufferScale;
  const int fbW = (int)(dd->DisplaySize.x * clipScale.x);
  const int fbH = (int)(dd->DisplaySize.y * clipScale.y);
  if (fbW <= 0 || fbH <= 0) {
    rlEnableBackfaceCulling();
    rlEnableDepthTest();
    return;
  }
  for (int i = 0; i < dd->CmdListsCount; ++i) {
    const ImDrawList *dl = dd->CmdLists[i];
    const ImDrawVert *vb = dl->VtxBuffer.Data;
    const ImDrawIdx *ib = dl->IdxBuffer.Data;
    for (const ImDrawCmd &cmd : dl->CmdBuffer) {
      if (cmd.UserCallback) {
        rlDrawRenderBatchActive();
        rlDisableScissorTest();
        cmd.UserCallback(dl, &cmd);
        rlDrawRenderBatchActive();
        rlDisableDepthTest();
        rlDisableBackfaceCulling();
        continue;
      }
      ImVec2 clipMin((cmd.ClipRect.x - clipOff.x) * clipScale.x,
                     (cmd.ClipRect.y - clipOff.y) * clipScale.y);
      ImVec2 clipMax((cmd.ClipRect.z - clipOff.x) * clipScale.x,
                     (cmd.ClipRect.w - clipOff.y) * clipScale.y);
      clipMin.x = std::clamp(clipMin.x, 0.0f, (float)fbW);
      clipMin.y = std::clamp(clipMin.y, 0.0f, (float)fbH);
      clipMax.x = std::clamp(clipMax.x, 0.0f, (float)fbW);
      clipMax.y = std::clamp(clipMax.y, 0.0f, (float)fbH);
      if (clipMax.x <= clipMin.x || clipMax.y <= clipMin.y) continue;
      int sx = (int)clipMin.x;
      int sy = fbH - (int)clipMax.y;
      int sw = (int)(clipMax.x - clipMin.x);
      int sh = (int)(clipMax.y - clipMin.y);
      if (sw <= 0 || sh <= 0) continue;
      rlDrawRenderBatchActive();
      rlEnableScissorTest();
      rlScissor(sx, sy, sw, sh);
      rlSetTexture((unsigned int)(size_t)cmd.GetTexID());
      rlBegin(RL_TRIANGLES);
      for (unsigned int e = 0; e < cmd.ElemCount; e += 3) {
        for (unsigned int k = 0; k < 3; ++k) {
          const ImDrawVert &v = vb[cmd.VtxOffset + ib[cmd.IdxOffset + e + k]];
          rlTexCoord2f(v.uv.x, v.uv.y);
          rlColor4ub(v.col & 255, (v.col >> 8) & 255, (v.col >> 16) & 255, v.col >> 24);
          rlVertex2f(v.pos.x, v.pos.y);
        }
      }
      rlEnd();
      rlDrawRenderBatchActive();
      rlDisableScissorTest();
    }
  }
  rlSetTexture(0);
  rlEnableBackfaceCulling();
  rlEnableDepthTest();
  if (diag_enabled() && renderDiag <= 4) {
    std::printf("diag render end\n");
    fflush(stdout);
  }
}

static bool draw_hairline_splitter(const char *id, ImVec2 position,
                                   ImVec2 grabSize, bool vertical,
                                   float &ratio, float minimumRatio,
                                   float maximumRatio, float pointerOrigin,
                                   float pointerExtent)
{
  ImGui::SetNextWindowPos(position);
  ImGui::SetNextWindowSize(grabSize);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
  ImGui::Begin(id, nullptr,
      ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground |
      ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
      ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoDocking |
      ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoFocusOnAppearing);
  ImGui::InvisibleButton("##grab", grabSize);
  const bool hovered = ImGui::IsItemHovered();
  const bool active = ImGui::IsItemActive();
  if (hovered || active)
    ImGui::SetMouseCursor(vertical ? ImGuiMouseCursor_ResizeNS : ImGuiMouseCursor_ResizeEW);
  if (active) {
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    const float pointer = vertical ? mouse.y : mouse.x;
    ratio = splitter_ratio_from_pointer(pointer, pointerOrigin, pointerExtent,
                                         minimumRatio, maximumRatio);
  }
  ImGui::End();
  ImGui::PopStyleVar();
  return hovered || active;
}

static void draw_splitter_hairline(ImVec2 start, ImVec2 end, bool highlighted)
{
  const ImU32 color = ImGui::GetColorU32(highlighted
      ? ImVec4(0.29f, 0.56f, 0.85f, 1.0f)
      : ImVec4(0.1725f, 0.1725f, 0.1725f, 1.0f));
  ImGui::GetForegroundDrawList()->AddLine(start, end, color,
                                          splitter_hairline_width());
}

static void handle_shortcuts(EditorApp &app)
{
  if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_N)) {
    app.new_scene();
  }
  if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_O)) app.open_scene(app.scenePath);
  if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_S)) app.save_scene(app.scenePath);
  if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Z)) app.undo();
  if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Y)) app.redo();
  if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_1)) app.workspace = Workspace::Scene;
  if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_2)) app.workspace = Workspace::Landscape;
  if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_3)) app.workspace = Workspace::Animation;
  if (ImGui::IsKeyPressed(ImGuiKey_Escape) && app.playing) {
    app.stop_play();
    return;
  }
  if (ImGui::IsKeyPressed(ImGuiKey_Escape)) {
    if (app.contextInspectorOpen &&
        dismiss_unpinned_context(true, app.contextInspectorPinned))
      app.contextInspectorOpen = false;
    if (app.quickContextOpen) app.quickContextOpen = false;
  }

  if (ImGui::IsKeyPressed(ImGuiKey_F5)) app.launch_game();
  if (!ImGui::GetIO().WantTextInput && !ImGui::GetIO().WantCaptureKeyboard &&
      !ImGui::IsMouseDown(ImGuiMouseButton_Right)) {
    if (ImGui::IsKeyPressed(ImGuiKey_T) && !ImGui::GetIO().KeyMods)
      app.transform = TransformMode::Translate;
    if (ImGui::IsKeyPressed(ImGuiKey_R) && !ImGui::GetIO().KeyMods)
      app.transform = TransformMode::Rotate;
    if (ImGui::IsKeyPressed(ImGuiKey_S) && !ImGui::GetIO().KeyMods)
      app.transform = TransformMode::Scale;
  }
  if (ImGui::IsKeyPressed(ImGuiKey_F2) && app.selected > 0) app.renameSelected = true;
  if (ImGui::IsKeyPressed(ImGuiKey_Delete) && app.selected > 0) {
    app.snapshot();
    app.doc.remove_node(app.selected);
    app.selected = 1;
    app.log("deleted node");
  }
}

int run_editor(EditorApp &app, int argc, char **argv)
{
  (void)argc;
  (void)argv;
  SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_MSAA_4X_HINT | FLAG_WINDOW_HIGHDPI);
  InitWindow(1600, 900, "Fleeb Studio");
  // Raylib exits on Escape by default. Studio owns Escape for Play/Stop and
  // popover dismissal, so only the native window close event should quit.
  SetExitKey(KEY_NULL);
  SetTargetFPS(60);

  ImGui::CreateContext();
  ImGuiIO &io = ImGui::GetIO();
  io.ConfigFlags |= ImGuiConfigFlags_DockingEnable | ImGuiConfigFlags_NavEnableKeyboard;
  io.ConfigDockingWithShift = false;
  io.BackendPlatformName = "raylib";
  io.BackendRendererName = "rlgl";
  io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures | ImGuiBackendFlags_RendererHasVtxOffset;
  StudioTheme::load_fonts(io);
  Vector2 dpi = GetWindowScaleDPI();
  float dpiScale = std::max(1.0f, std::max(dpi.x, dpi.y));
  StudioTheme::apply_style(dpiScale);
  app.log("Fleeb Studio ready - default project: %s", app.projectDir.c_str());

  int smokeFrame = 0;
  int smokeResult = 0;
  std::filesystem::path smokeDir;
  if (app.smokeTest) {
    smokeDir = std::filesystem::temp_directory_path() /
      ("dagor-studio-smoke-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::filesystem::create_directories(smokeDir);
    app.selected = app.doc.add_node("Smoke box", "Box");
    app.doc.find(app.selected)->pos[0] = 2;
    app.doc.add_node("Smoke light", "Light");
  }
  static int diagFrame = 0;
  while (!WindowShouldClose()) {
    ++diagFrame;
    if (app.smokeTest) {
      ++smokeFrame;
      app.workspace = smokeFrame <= 6 ? Workspace::Scene : smokeFrame <= 12 ? Workspace::Landscape : Workspace::Animation;
      if (smokeFrame == 7) {
        app.snapshot(); app.brush = BrushKind::Raise;
        for (int stroke=0;stroke<10;++stroke) app.apply_brush(32,32);
        app.terrainWire = true;
      }
      if (smokeFrame == 13) {
        Node *n = app.doc.find(app.selected);
        if (n) {
          n->keys[0] = {{0, {0,0,0}}, {1, {4,0,0}}};
          app.doc.events.push_back({0.5f, "smoke_notify"});
        }
        app.animTime = 0.5f;
      }
    }
    if (app.workspace != Workspace::Animation) { app.animationPreview = false; app.animPlaying = false; }
    feed_input();
    ImGui::NewFrame();
    handle_shortcuts(app);
    if (app.playing) {
      PlayInput input;
      input.forward = IsKeyDown(KEY_W);
      input.backward = IsKeyDown(KEY_S);
      input.left = IsKeyDown(KEY_A);
      input.right = IsKeyDown(KEY_D);
      input.jump = IsKeyDown(KEY_SPACE);
      input.sprint = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
      app.advance_play(input, io.DeltaTime);
    }
    app.advance_animation(io.DeltaTime);

    app.contextPopupHovered = false;
    draw_top_bar(app);
    if (app.playing) {
      ImGuiViewport *viewport = ImGui::GetMainViewport();
      const float pillWidth = 205.0f;
      ImGui::SetNextWindowPos({viewport->WorkPos.x + (viewport->WorkSize.x - pillWidth) * 0.5f,
                               viewport->WorkPos.y + 7.0f});
      ImGui::SetNextWindowSize({pillWidth, 30.0f});
      ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 14.0f);
      ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10.0f, 5.0f));
      ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.10f, 0.22f, 0.17f, 0.94f));
      ImGui::Begin("##play_mode_pill", nullptr, ImGuiWindowFlags_NoDecoration |
          ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
          ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoFocusOnAppearing);
      ImGui::TextColored(ImVec4(0.55f, 0.88f, 0.69f, 1.0f), "Playing");
      ImGui::SameLine();
      ImGui::TextDisabled("Stop  (Esc / F5)");
      ImGui::End();
      ImGui::PopStyleColor();
      ImGui::PopStyleVar(2);
    }
    ImGuiViewport *mainViewport = ImGui::GetMainViewport();
    ImVec2 area = mainViewport->WorkPos;
    ImVec2 areaSize = mainViewport->WorkSize;
    const float statusHeight = 34.0f;
    const float grabSize = splitter_grab_width();
    const float contentHeight = std::max(1.0f, areaSize.y - statusHeight);
    const float contentWidth = areaSize.x;
    const float outputHeight = app.outputDrawerOpen
        ? flex_split_extent(contentHeight, app.outputDrawerHeightRatio, 120.0f)
        : 0.0f;
    const float paneHeight = contentHeight - outputHeight;
    const float splitWidthAvailable = std::max(1.0f, contentWidth - grabSize);
    const float centerWidth = flex_split_extent(splitWidthAvailable,
        app.horizontalSplitRatio, 260.0f);
    const float rightWidth = splitWidthAvailable - centerWidth;
    const float rightAvailable = std::max(1.0f, paneHeight - grabSize);
    const float outlinerHeight = flex_split_extent(rightAvailable,
        app.rightColumnSplitRatio, 150.0f);
    const float assetsHeight = rightAvailable - outlinerHeight;
    const ImGuiCond layoutCondition = app.layoutUnlocked
        ? ImGuiCond_FirstUseEver : ImGuiCond_Always;

    if (app.workspace == Workspace::Scene) {
      ImGui::SetNextWindowPos(area, layoutCondition);
      ImGui::SetNextWindowSize({centerWidth, paneHeight}, layoutCondition);
      draw_viewport_panel(app);
    } else if (app.workspace == Workspace::Landscape) {
      ImGui::SetNextWindowPos(area, layoutCondition);
      ImGui::SetNextWindowSize({centerWidth, paneHeight}, layoutCondition);
      draw_landscape_panel(app);
    } else {
      ImGui::SetNextWindowPos(area, layoutCondition);
      ImGui::SetNextWindowSize({centerWidth, paneHeight}, layoutCondition);
      draw_animation_panel(app);
    }

    if (!app.layoutUnlocked) {
      const float workAreaLeft = area.x;
      const float workAreaWidth = splitWidthAvailable;
      const float rightColTop = area.y;
      const float rightColHeight = rightAvailable;
      const float dividerX = area.x + centerWidth;
      const float dividerY = area.y + outlinerHeight;
      const float toolbarClearance = 92.0f;
      bool verticalSplitterHot = draw_hairline_splitter(
          "##viewport_right_splitter_top",
          {dividerX - grabSize * 0.5f, area.y},
          {grabSize, outlinerHeight}, false, app.horizontalSplitRatio,
          0.35f, 0.85f, workAreaLeft, workAreaWidth);
      if (app.assetDrawerOpen) {
        const float assetBodyTop = dividerY + grabSize + 108.0f;
        const float assetBodyHeight = std::max(1.0f,
            area.y + paneHeight - assetBodyTop);
        verticalSplitterHot |= draw_hairline_splitter(
            "##viewport_right_splitter_bottom",
            {dividerX - grabSize * 0.5f, assetBodyTop},
            {grabSize, assetBodyHeight}, false, app.horizontalSplitRatio,
            0.35f, 0.85f, workAreaLeft, workAreaWidth);
        const bool horizontalSplitterHot = draw_hairline_splitter(
            "##outliner_assets_splitter",
            {area.x + centerWidth + grabSize + toolbarClearance,
             dividerY - grabSize * 0.5f},
            {std::max(1.0f, rightWidth - toolbarClearance), grabSize}, true,
            app.rightColumnSplitRatio, 0.2f, 0.8f,
            rightColTop, rightColHeight);
        draw_splitter_hairline(
            {area.x + centerWidth + grabSize, dividerY},
            {area.x + centerWidth + grabSize + rightWidth, dividerY},
            horizontalSplitterHot);
      } else {
        verticalSplitterHot |= draw_hairline_splitter(
            "##viewport_right_splitter_bottom",
            {dividerX - grabSize * 0.5f, area.y + outlinerHeight},
            {grabSize, std::max(1.0f, paneHeight - outlinerHeight)}, false,
            app.horizontalSplitRatio, 0.35f, 0.85f, workAreaLeft,
            workAreaWidth);
      }
      draw_splitter_hairline({dividerX, area.y},
          {dividerX, area.y + paneHeight}, verticalSplitterHot);
    }

    const float rightX = area.x + centerWidth + grabSize;
    if (app.assetDrawerOpen) {
      ImGui::SetNextWindowPos({rightX, area.y}, layoutCondition);
      ImGui::SetNextWindowSize({rightWidth, outlinerHeight}, layoutCondition);
    } else {
      ImGui::SetNextWindowPos({rightX, area.y}, layoutCondition);
      ImGui::SetNextWindowSize({rightWidth, paneHeight}, layoutCondition);
    }
    draw_scene_tree_panel(app);

    if (app.assetDrawerOpen) {
      ImGui::SetNextWindowPos({rightX, area.y + outlinerHeight + grabSize}, layoutCondition);
      ImGui::SetNextWindowSize({rightWidth, assetsHeight}, layoutCondition);
      draw_filesystem_panel(app);
    }

    if (app.outputDrawerOpen) {
      ImGui::SetNextWindowPos({area.x, area.y + paneHeight}, layoutCondition);
      ImGui::SetNextWindowSize({contentWidth, outputHeight}, layoutCondition);
      draw_console_panel(app);
    }

    if (app.showInspectorFallback) {
      ImGui::SetNextWindowPos({area.x + centerWidth * 0.45f, area.y + paneHeight * 0.12f}, ImGuiCond_FirstUseEver);
      ImGui::SetNextWindowSize({350.0f, std::min(520.0f, paneHeight - 20.0f)}, ImGuiCond_FirstUseEver);
      draw_inspector_panel(app);
    }


    ImGui::SetNextWindowPos({area.x, area.y + areaSize.y - statusHeight});
    ImGui::SetNextWindowSize({areaSize.x, statusHeight});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10.0f, 5.0f));
    ImGui::Begin("Status Bar", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoBringToFrontOnFocus |
        ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoSavedSettings);
    if (StudioTheme::pill_tab("Assets", app.assetDrawerOpen)) {
      app.assetDrawerOpen = !app.assetDrawerOpen;
    }
    ImGui::SameLine();
    if (StudioTheme::pill_tab("Output Log", app.outputDrawerOpen)) {
      app.outputDrawerOpen = !app.outputDrawerOpen;
    }
    if (app.playing) {
      ImGui::SameLine();
      const Node *player = app.doc.find(app.playSession.activeNode);
      if (player) {
        ImGui::TextDisabled("%.0f FPS  ·  %.2f ms  ·  Heading %.0f°  ·  XYZ %.1f / %.1f / %.1f",
            app.playSession.fps, app.playSession.frameTimeMs,
            std::fmod(app.cam.yaw * 180.0f / 3.14159265f + 360.0f, 360.0f),
            player->pos[0], player->pos[1], player->pos[2]);
      } else {
        ImGui::TextDisabled("%.0f FPS  ·  %.1fs  ·  Camera fallback",
            app.playSession.fps, app.playSession.elapsed);
      }
    }
    ImGui::SameLine();
    ImGui::PushFont(StudioTheme::mono_font(), 0.0f);
    ImGui::TextDisabled("%.90s", app.latestLog.empty() ? "Ready" : app.latestLog.c_str());
    ImGui::PopFont();
    ImGui::SameLine(ImGui::GetWindowWidth() - 250.0f);
    ImGui::TextColored(app.sceneDirty ? ImVec4(0.88f, 0.69f, 0.38f, 1.0f)
                                      : ImVec4(0.48f, 0.73f, 0.66f, 1.0f),
                       app.sceneDirty ? "● Unsaved" : "✓ Saved");
    int errorCount = 0;
    int warningCount = 0;
    for (const std::string &line : app.logs) {
      std::string lower = line;
      std::transform(lower.begin(), lower.end(), lower.begin(),
          [](unsigned char value) { return (char)std::tolower(value); });
      if (lower.find("error") != std::string::npos) ++errorCount;
      if (lower.find("warning") != std::string::npos || lower.find("warn:") != std::string::npos)
        ++warningCount;
    }
    ImGui::SameLine();
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(7.0f, 2.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 8.0f);
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.38f, 0.16f, 0.17f, 0.62f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.46f, 0.19f, 0.20f, 0.78f));
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.88f, 0.55f, 0.55f, 1.0f));
    ImGui::SmallButton(("! " + std::to_string(errorCount)).c_str());
    ImGui::PopStyleColor(3);
    ImGui::SameLine(0.0f, 5.0f);
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.38f, 0.29f, 0.13f, 0.62f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.48f, 0.36f, 0.16f, 0.78f));
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.88f, 0.72f, 0.43f, 1.0f));
    ImGui::SmallButton(("▲ " + std::to_string(warningCount)).c_str());
    ImGui::PopStyleColor(3);
    ImGui::PopStyleVar(2);
    ImGui::End();
    ImGui::PopStyleVar();

    if ((app.contextInspectorOpen || app.quickContextOpen) &&
        app.contextOpenedFrame != ImGui::GetFrameCount() &&
        ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !app.contextPopupHovered) {
      if (app.contextInspectorOpen && !app.contextInspectorPinned)
        app.contextInspectorOpen = false;
      app.quickContextOpen = false;
    }

    if (diag_enabled() && diagFrame <= 4)
      for (ImGuiWindow *w : ImGui::GetCurrentContext()->Windows)
        std::printf("diag win %s active=%d hidden=%d collapsed=%d drawcmds=%d\n", w->Name,
                    (int)w->Active, (int)w->Hidden, (int)w->Collapsed,
                    (int)w->DrawList->CmdBuffer.size());
    ImGui::Render();
    const ImDrawData *dd = ImGui::GetDrawData();
    update_textures(const_cast<ImDrawData*>(dd));
    if (diag_enabled() && diagFrame <= 4) {
      std::printf("DisplaySize: %.0f %.0f\n", dd->DisplaySize.x, dd->DisplaySize.y);
      std::printf("Fonts TexID: %p\n", (void *)(size_t)io.Fonts->TexRef.GetTexID());
      std::printf("CmdLists: %d\n", dd->CmdListsCount);
      std::printf("TotalVtx: %d\n", dd->TotalVtxCount);
    }
    if (diagFrame == 3 && diag_enabled()) {
      ImDrawData *dd = ImGui::GetDrawData();
      std::printf("diag valid=%d cmdlists=%d textures=%d\n", (int)dd->Valid,
                  dd->CmdListsCount, dd->Textures ? (int)dd->Textures->size() : -1);
      if (dd->Textures)
        for (ImTextureData *t : *dd->Textures)
          std::printf("diag tex %dx%d status=%d id=%llu\n", t->Width, t->Height,
                      (int)t->Status, (unsigned long long)(size_t)t->TexID);
      std::printf("diag font atlas texid=%llu texdata=%p\n",
                  (unsigned long long)(size_t)io.Fonts->TexRef.GetTexID(),
                  (void *)io.Fonts->TexData);
      for (int i = 0; i < dd->CmdListsCount; ++i) {
        const ImDrawList *l = dd->CmdLists[i];
        std::printf("diag list %d vtx=%d idx=%d cmds=%d\n", i, l->VtxBuffer.size(),
                    l->IdxBuffer.size(), l->CmdBuffer.size());
        int shown = 0;
        for (const ImDrawCmd &c : l->CmdBuffer) {
          if (shown++ >= 6) break;
          std::printf("diag cmd elem=%u tex=%llu clip=[%.0f %.0f %.0f %.0f]\n",
                      c.ElemCount, (unsigned long long)(size_t)c.GetTexID(),
                      c.ClipRect.x, c.ClipRect.y, c.ClipRect.z, c.ClipRect.w);
        }
        if (l->VtxBuffer.size())
          std::printf("diag vtx0 pos=[%.1f %.1f] uv=[%.3f %.3f] col=%08x\n",
                      l->VtxBuffer[0].pos.x, l->VtxBuffer[0].pos.y,
                      l->VtxBuffer[0].uv.x, l->VtxBuffer[0].uv.y, l->VtxBuffer[0].col);
      }
      fflush(stdout);
    }
    BeginDrawing();
    ClearBackground(Color{16, 18, 20, 255});
    render_draw_data(ImGui::GetDrawData());
    if (app.smokeTest && (smokeFrame == 6 || smokeFrame == 12 || smokeFrame == 24)) {
      const char *name = smokeFrame == 6 ? "scene.png" : smokeFrame == 12 ? "landscape.png" : "animation.png";
      rlDrawRenderBatchActive();
      Image image = LoadImageFromScreen();
      ExportImage(image, (smokeDir / name).string().c_str());
      UnloadImage(image);
      std::printf("smoke workspace: %s\n", name);
    }
    EndDrawing();
    if (app.smokeTest && smokeFrame >= 24) {
      auto check = [&](bool ok, const char *label) {
        std::printf("smoke %s: %s\n", label, ok ? "PASS" : "FAIL");
        if (!ok) smokeResult = 1;
      };
      Node *n = app.doc.find(app.selected);
      auto dragged = n->keys[0][1].value;
      Node halfway = app.preview_node_at(*n, 0.5f);
      check(std::fabs(halfway.pos[0] - dragged[0] * 0.5f) < 0.001f &&
            std::fabs(halfway.pos[2] - dragged[2] * 0.5f) < 0.001f, "interpolation");
      app.animSpeed = 2.0f;
      app.animPlaying = true;
      app.animTime = 0.4f;
      app.advance_animation(0.2f);
      check(std::fabs(app.animTime - 0.8f) < 0.001f, "viewer playback speed");
      check(!app.logs.empty() && app.logs.back().find("smoke_notify") != std::string::npos, "notify");
      app.snapshot();
      int id = app.doc.add_node("Round trip \"node\"", "Sphere");
      check(app.doc.set_parent(id, app.selected), "reparent");
      check(app.doc.undo_change() && !app.doc.find(id), "undo");
      check(app.doc.redo_change() && app.doc.find(id), "redo");
      app.snapshot();
      app.doc.find(id)->name = "Renamed";
      app.doc.find(id)->pos[1] = 7;
      check(app.doc.undo_change() && app.doc.find(id)->pos[1] == 0, "transform undo");
      check(app.doc.redo_change() && app.doc.find(id)->name == "Renamed", "rename redo");
      app.snapshot();
      app.doc.remove_node(id);
      check(app.doc.undo_change() && app.doc.find(id), "delete undo");
      std::string file = (smokeDir / "scene.json").string(), err;
      check(app.doc.save_json(file, &err), "save");
      SceneDoc loaded;
      check(loaded.load_json(file, &err) && loaded.find(id) && loaded.find(id)->parent == app.selected &&
            loaded.height == app.doc.height && loaded.events.size() == app.doc.events.size() &&
            loaded.find(app.selected) && loaded.find(app.selected)->keys[0][1].value == dragged, "reload");
      std::printf("smoke artifacts: %s\n", smokeDir.string().c_str());
      break;
    }
  }

  ImGui::DestroyContext();
  CloseWindow();
  return smokeResult;
}

int editor_self_test()
{
  int checks = 0, failed = 0;
  auto check = [&](bool ok) { ++checks; if (!ok) { ++failed; std::fprintf(stderr, "self-test check %d failed\n", checks); } };

  SceneDoc d;
  d.reset();
  check(d.nodes.size() == 1 && d.nodes[0].id == 1);
  int a = d.add_node("Cube", "Mesh", 1);
  int b = d.add_node("Light", "Light", a);
  check(a == 2 && b == 3);
  d.snapshot();
  d.find(a)->pos[0] = 5.0f;
  check(d.set_parent(b, 1) && d.find(b)->parent == 1);
  check(d.undo_change());
  check(d.find(a)->pos[0] == 0.0f && d.find(b)->parent == a);
  check(d.redo_change());
  check(d.find(a)->pos[0] == 5.0f && d.find(b)->parent == 1);

  namespace fs = std::filesystem;
  fs::path tmp = fs::temp_directory_path() / "dagor_studio_selftest.json";
  std::string err;
  check(d.save_json(tmp.string(), &err));
  SceneDoc loaded;
  check(loaded.load_json(tmp.string(), &err));
  check(loaded.nodes.size() == d.nodes.size());
  const Node *ln = loaded.find(a);
  check(ln && ln->name == "Cube" && ln->pos[0] == 5.0f);
  check(loaded.environment.sunElevation == Environment{}.sunElevation);
  check(loaded.find(b) && loaded.find(b)->light.type == "Point");
  d.find(a)->assetPath = "assets/models/test-cube.glb";
  d.find(a)->pos[0] = 3.25f; d.find(a)->rot[1] = 42.0f; d.find(a)->scale[2] = 1.75f;
  check(d.save_json(tmp.string(), &err));
  check(loaded.load_json(tmp.string(), &err));
  check(loaded.find(a) && loaded.find(a)->assetPath == "assets/models/test-cube.glb" &&
        loaded.find(a)->pos[0] == 3.25f && loaded.find(a)->rot[1] == 42.0f && loaded.find(a)->scale[2] == 1.75f);

  // Build a tiny GLB in memory: one indexed triangle with explicit normals.
  using glbjson = nlohmann::json;
  std::vector<unsigned char> binary;
  auto appendFloat=[&](float value) { unsigned char bytes[4]; std::memcpy(bytes,&value,4); binary.insert(binary.end(),bytes,bytes+4); };
  const float vertices[9]={-1,0,-1, 1,0,-1, 0,2,1};
  const float normals[9]={0,0,1, 0,0,1, 0,0,1};
  for(float value:vertices) appendFloat(value);
  for(float value:normals) appendFloat(value);
  for (unsigned char value : {0,0,1,0,2,0,0,0}) binary.push_back(value); // u16 indices + chunk padding
  glbjson glbJson={{"asset",{{"version","2.0"}}},
    {"buffers",glbjson::array({{{"byteLength",(int)binary.size()}}})},
    {"bufferViews",glbjson::array({{{"buffer",0},{"byteOffset",0},{"byteLength",36}},{{"buffer",0},{"byteOffset",36},{"byteLength",36}},{{"buffer",0},{"byteOffset",72},{"byteLength",6}}})},
    {"accessors",glbjson::array({{{"bufferView",0},{"componentType",5126},{"count",3},{"type","VEC3"}},{{"bufferView",1},{"componentType",5126},{"count",3},{"type","VEC3"}},{{"bufferView",2},{"componentType",5123},{"count",3},{"type","SCALAR"}}})},
    {"meshes",glbjson::array({{{"primitives",glbjson::array({{{"attributes",{{"POSITION",0},{"NORMAL",1}}},{"indices",2}}})}}})}};
  std::string jsonText=glbJson.dump(); while(jsonText.size()%4) jsonText.push_back(' ');
  auto appendU32=[](std::vector<unsigned char> &out,uint32_t value) { for(int i=0;i<4;++i) out.push_back((value>>(i*8))&255); };
  std::vector<unsigned char> glb; appendU32(glb,0x46546c67); appendU32(glb,2); appendU32(glb,12+8+(uint32_t)jsonText.size()+8+(uint32_t)binary.size());
  appendU32(glb,(uint32_t)jsonText.size()); appendU32(glb,0x4e4f534a); glb.insert(glb.end(),jsonText.begin(),jsonText.end());
  appendU32(glb,(uint32_t)binary.size()); appendU32(glb,0x004e4942); glb.insert(glb.end(),binary.begin(),binary.end());
  fs::path glbPath=fs::temp_directory_path()/"dagor_studio_selftest.glb";
  { std::ofstream file(glbPath,std::ios::binary); file.write((const char*)glb.data(),(std::streamsize)glb.size()); }
  GltfModel gltfModel; check(load_glb(glbPath.string(),gltfModel,&err));
  check(gltfModel.meshes.size()==1 && gltfModel.vertex_count()==3 && gltfModel.triangle_count()==1);
  check(gltfModel.meshes[0].normals.size()==3 && gltfModel.meshes[0].normals[0][2]==1.0f);
  check(gltfModel.boundsMin[0]==-1.0f && gltfModel.boundsMax[1]==2.0f && gltfModel.boundsMax[2]==1.0f);
  { std::ofstream bad(glbPath,std::ios::binary); bad.write("glTF",4); }
  check(!load_glb(glbPath.string(),gltfModel,&err) && err.find("truncated")!=std::string::npos);
  fs::remove(glbPath);
  // Both triangles of a flat quad share the same outward face normal.
  auto crossTest=[](std::array<float,3> a,std::array<float,3> b) { return std::array<float,3>{a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]}; };
  auto subTest=[](std::array<float,3> a,std::array<float,3> b) { return std::array<float,3>{a[0]-b[0],a[1]-b[1],a[2]-b[2]}; };
  std::array<float,3> q0{0,0,0},q1{1,0,0},q2{1,1,0},q3{0,1,0};
  auto faceNormal=crossTest(subTest(q1,q0),subTest(q2,q0));
  auto secondNormal=crossTest(subTest(q2,q0),subTest(q3,q0));
  check(faceNormal==secondNormal);

  const std::string appBlk = "templates/minimal_workspace/application.blk";
  const std::string levelBlk = "templates/minimal_workspace/levels/test.level.blk";
  DataBlockDocument parsed;
  check(d.parse_blk(appBlk, parsed, &err) && !parsed.blocks.empty());
  check(d.parse_blk(levelBlk, parsed, &err));
  check(d.parse_blk("samples/dngSceneViewer/prog/gameBase/gamedata/templates/lights.blk", parsed, &err) &&
        parsed.blocks.size() > 10 && parsed.blocks[0].name == "local_light");
  check(d.parse_blk("samples/dngSceneViewer/prog/gameBase/gamedata/templates/viewer.entities.blk", parsed, &err) &&
        parsed.blocks.size() > 10);
  bool hasLevelEntity = false;
  bool hasTransform = false;
  std::function<void(const DataBlockNode &)> inspectBlocks = [&](const DataBlockNode &block) {
    if (block.name == "level" || block.name == "player") hasLevelEntity = true;
    for (const auto &value : block.values)
      if (value.name == "transform" || value.name == "base_transform") hasTransform = true;
    for (const auto &child : block.children) inspectBlocks(child);
  };
  for (const auto &block : parsed.blocks) inspectBlocks(block);
  check(hasLevelEntity && hasTransform);
  const fs::path malformed = fs::temp_directory_path() / "dagor_studio_bad.blk";
  { std::ofstream out(malformed); out << "broken {\n value:r=1\n child {\n"; }
  check(!d.parse_blk(malformed.string(), parsed, &err) && err.find("line 4:") != std::string::npos);
  fs::remove(malformed);
  SceneDoc blkScene;
  blkScene.reset();
  check(blkScene.import_blk("samples/dngSceneViewer/prog/gameBase/gamedata/templates/lights.blk", &err));
  bool foundLight = false;
  for (const Node &node : blkScene.nodes)
    if (node.name == "local_light" && node.type == "Light") foundLight = true;
  check(foundLight);
  bool mappedLightRadius = false;
  for (const Node &node : blkScene.nodes)
    if (node.name == "local_light" && node.type == "Light" && node.light.range == 8.0f)
      mappedLightRadius = true;
  check(mappedLightRadius);
  bool mappedLightColor = false;
  for (const Node &node : blkScene.nodes)
    if (node.name == "local_light" && node.type == "Light" &&
        node.light.color[0] > 0.9f && node.light.color[1] > 0.9f)
      mappedLightColor = true;
  check(mappedLightColor);

  SceneDoc entityScene;
  entityScene.reset();
  check(entityScene.import_blk("samples/dngSceneViewer/prog/gameBase/gamedata/templates/viewer.entities.blk", &err));
  const Node *levelEntity = nullptr;
  const Node *playerEntity = nullptr;
  for (const Node &node : entityScene.nodes) {
    if (node.name == "level" && node.parent == 1) levelEntity = &node;
    if (node.name == "player" && node.parent == 1) playerEntity = &node;
  }
  check(levelEntity && playerEntity && levelEntity->type == "Entity" &&
        !levelEntity->props.empty() && !playerEntity->props.empty() &&
        levelEntity->tags.find("template=\"replicating\"") != std::string::npos);
  bool playerHasChild = false;
  for (const Node &node : entityScene.nodes)
    if (playerEntity && node.parent == playerEntity->id) playerHasChild = true;
  check(playerHasChild);

  SceneDoc fullState;
  fullState.reset();
  const int floorId = fullState.add_node("Floor", "Box", 1);
  fullState.find(floorId)->scale[0] = 12.0f;
  fullState.find(floorId)->material = "concrete";
  const int coverOne = fullState.add_node("Cover One", "Box", floorId);
  fullState.find(coverOne)->pos[0] = -2.0f;
  const int coverTwo = fullState.add_node("Cover Two", "Box", floorId);
  fullState.find(coverTwo)->pos[0] = 2.0f;
  const int lightId = fullState.add_node("Key Light", "Light", 1);
  fullState.find(lightId)->light.intensity = 4.25f;
  fullState.shadingMode = 3;
  fullState.matcapPreset = 2;
  check(fullState.save_json(tmp.string(), &err));
  SceneDoc fullStateLoaded;
  check(fullStateLoaded.load_json(tmp.string(), &err));
  check(fullStateLoaded.find(coverOne) && fullStateLoaded.find(coverOne)->parent == floorId &&
        fullStateLoaded.find(coverTwo) && fullStateLoaded.find(coverTwo)->parent == floorId);
  check(fullStateLoaded.find(floorId) && fullStateLoaded.find(floorId)->material == "concrete" &&
        fullStateLoaded.find(floorId)->scale[0] == 12.0f);
  check(fullStateLoaded.find(lightId) && fullStateLoaded.find(lightId)->light.intensity == 4.25f);
  check(fullStateLoaded.shadingMode == 3 && fullStateLoaded.matcapPreset == 2);

  d.environment.sunElevation = 27.5f;
  d.environment.sunAzimuth = 142.0f;
  d.environment.sunColor = {0.8f, 0.7f, 0.6f};
  d.environment.sunIntensity = 1.7f;
  d.environment.ambientColor = {0.2f, 0.3f, 0.4f};
  d.environment.groundColor = {0.12f, 0.11f, 0.10f};
  d.environment.ambientIntensity = 0.62f;
  d.environment.skyTop = {0.1f, 0.2f, 0.3f};
  d.environment.skyHorizon = {0.4f, 0.5f, 0.6f};
  d.environment.fogEnabled = true;
  d.environment.fogColor = {0.6f, 0.65f, 0.7f};
  d.environment.fogStart = 12.0f;
  d.environment.fogEnd = 72.0f;
  d.environment.exposure = 1.25f;
  d.environment.tonemap = "Reinhard";
  Node *light = d.find(b);
  light->light.type = "Spot";
  light->light.color = {0.9f, 0.4f, 0.2f};
  light->light.intensity = 3.5f;
  light->light.range = 18.0f;
  light->light.spotAngle = 32.0f;
  int directionalId = d.add_node("Directional", "Light");
  d.find(directionalId)->light.type = "Directional";
  d.find(directionalId)->light.color = {0.3f, 0.5f, 0.9f};
  d.find(directionalId)->light.intensity = 0.8f;
  check(d.save_json(tmp.string(), &err));
  SceneDoc lightingLoaded;
  check(lightingLoaded.load_json(tmp.string(), &err));
  const Environment &savedEnvironment = lightingLoaded.environment;
  check(savedEnvironment.sunElevation == 27.5f && savedEnvironment.sunAzimuth == 142.0f &&
        savedEnvironment.sunColor == d.environment.sunColor && savedEnvironment.sunIntensity == 1.7f);
  check(savedEnvironment.ambientColor == d.environment.ambientColor &&
        savedEnvironment.groundColor == d.environment.groundColor && savedEnvironment.ambientIntensity == 0.62f);
  check(savedEnvironment.skyTop == d.environment.skyTop && savedEnvironment.skyHorizon == d.environment.skyHorizon);
  check(savedEnvironment.fogEnabled && savedEnvironment.fogColor == d.environment.fogColor &&
        savedEnvironment.fogStart == 12.0f && savedEnvironment.fogEnd == 72.0f);
  check(savedEnvironment.exposure == 1.25f && savedEnvironment.tonemap == "Reinhard");
  const Node *savedLight = lightingLoaded.find(b);
  check(savedLight && savedLight->light.type == "Spot" && savedLight->light.color == d.find(b)->light.color &&
        savedLight->light.intensity == 3.5f && savedLight->light.range == 18.0f && savedLight->light.spotAngle == 32.0f);
  const Node *savedDirectional = lightingLoaded.find(directionalId);
  check(savedDirectional && savedDirectional->light.type == "Directional" &&
        savedDirectional->light.color == d.find(directionalId)->light.color &&
        savedDirectional->light.intensity == 0.8f);

  fs::path legacy = fs::temp_directory_path() / "dagor_studio_legacy_scene.json";
  { std::ofstream out(legacy); out << R"({"version":2,"nodes":[{"id":1,"name":"Root","type":"Node"},{"id":2,"name":"Old Light","type":"Light","parent":1}]})"; }
  SceneDoc oldScene;
  check(oldScene.load_json(legacy.string(), &err));
  const Node *oldLight = oldScene.find(2);
  check(oldScene.environment.sunIntensity == Environment{}.sunIntensity &&
        oldScene.environment.tonemap == "ACES" && oldLight && oldLight->light.type == "Point" &&
        oldScene.shadingMode == 3 && oldScene.matcapPreset == 0);
  fs::remove(legacy);
  d.shadingMode = 0;
  d.matcapPreset = 3;
  check(d.save_json(tmp.string(), &err));
  SceneDoc shadingLoaded;
  check(shadingLoaded.load_json(tmp.string(), &err) && shadingLoaded.shadingMode == 0 && shadingLoaded.matcapPreset == 3);
  fs::remove(tmp);
  fs::remove(tmp.string() + ".height.json");

  check(box_outer_edge_count() == 12);
  check(shading_mode_count() == 4 && next_shading_mode(ShadingMode::Wireframe) == ShadingMode::MatCap &&
        next_shading_mode(ShadingMode::MatCap) == ShadingMode::Lit);
  check(static_cast<int>(MatCapPreset::StudioClay) == 0 && matcap_preset_count() == 4);
  for (int preset = 0; preset < matcap_preset_count(); ++preset) {
    const std::array<std::array<float, 3>, 3> normals{{
        {{0,0,1}}, {{1,0,0.001f}}, {{0,0,-1}}}};
    for (const auto &normal : normals) {
      auto color = matcap_rgb((MatCapPreset)preset, normal);
      check(color[0] >= 0.0f && color[0] <= 1.0f && color[1] >= 0.0f &&
            color[1] <= 1.0f && color[2] >= 0.0f && color[2] <= 1.0f);
    }
  }
  check(contact_shadow_alpha(0.0f) > contact_shadow_alpha(2.0f) &&
        contact_shadow_alpha(20.0f) < 0.01f);
  check(contact_shadow_footprint(2.0f) > contact_shadow_footprint(0.5f));
  // Simulate the ImGui item state from a live frame. WantCaptureMouse is
  // deliberately not a blocker for a hovered viewport canvas.
  CameraInputState input;
  input.canvasHovered = true;
  input.rightDown = true;
  input.wantCaptureMouse = true;
  CameraInputActions actions = camera_input_actions(input);
  check(actions.canvasInput && actions.orbit);
  auto liveOrbit = camera_orbit_delta(0.7f, 0.55f, 18.0f, -9.0f);
  check(liveOrbit[0] != 0.7f && liveOrbit[1] != 0.55f);

  input = {};
  input.viewportFocused = true;
  actions = camera_input_actions(input);
  check(actions.keyboardInput);
  auto liveFly = camera_fly_delta(0.7f, 0.55f, 8.0f, 1.0f, 0.0f, 0.0f, 0.1f, false);
  float movedDistance = 0.0f;
  if (actions.keyboardInput)
    movedDistance = std::fabs(liveFly[0]) + std::fabs(liveFly[1]) + std::fabs(liveFly[2]);
  check(movedDistance > 0.0f);
  input.rightDown = true;
  actions = camera_input_actions(input);
  check(actions.fly);

  input.wantTextInput = true;
  actions = camera_input_actions(input);
  check(!actions.keyboardInput && !actions.fly);
  input = {};
  input.otherWindowHovered = true; // Outliner is above the viewport canvas.
  input.rightDown = true;
  actions = camera_input_actions(input);
  check(!actions.canvasInput && !actions.orbit && !actions.pan);
  input.otherWindowHovered = true; // Same rule for the pinned Inspector.
  input.canvasActive = true;
  actions = camera_input_actions(input);
  check(!actions.canvasInput && !actions.orbit);

  input = {};
  input.canvasHovered = true;
  input.leftDown = true;
  input.altDown = true;
  actions = camera_input_actions(input);
  check(actions.orbit && !actions.pan);
  input.shiftDown = true;
  actions = camera_input_actions(input);
  check(actions.pan && !actions.orbit);
  input = {};
  input.canvasHovered = true;
  input.middleDown = true;
  actions = camera_input_actions(input);
  check(actions.pan);
  input = {};
  input.canvasHovered = true;
  input.rightDown = true;
  input.altDown = true;
  actions = camera_input_actions(input);
  check(actions.zoomDrag && !actions.orbit);
  input.hasWheel = true;
  actions = camera_input_actions(input);
  check(actions.wheelZoom);
  auto orbit = camera_orbit_delta(0.5f, 0.5f, 10.0f, 10.0f);
  check(std::fabs(orbit[0] - 0.42f) < 0.001f &&
        std::fabs(orbit[1] - 0.56f) < 0.001f);
  check(camera_zoom_distance(24.0f, 1.0f) < 24.0f);
  check(camera_zoom_distance(24.0f, -1.0f) > 24.0f);

  float perspectiveScale = camera_perspective_scale(600.0f, 53.0f, 24.0f, 0.0f);
  float closeScale = camera_perspective_scale(600.0f, 53.0f, 24.0f, 12.0f);
  check(perspectiveScale > 0.0f && std::fabs(closeScale / perspectiveScale - 2.0f) < 0.001f);
  auto pan = camera_pan_delta(0.0f, 0.0f, 0.01f, 100.0f, 50.0f);
  check(std::fabs(pan[0] + 1.0f) < 0.001f &&
        std::fabs(pan[1] - 0.5f) < 0.001f && std::fabs(pan[2]) < 0.001f);

  ImVec2 projected = project_viewport_point({100, 100}, 10.0f, 1.0f, 0.0f,
                                            1.0f, 0.0f, {2.0f, 0.0f, 3.0f});
  check(projected.x == 120.0f && projected.y == 100.0f);
  check(std::fabs(advance_playback_time(0.2f, 0.1f, 2.0f, 1.0f) - 0.4f) < 0.001f);

  ImVec2 clampedLeft = clamp_popup_position({-20, 500}, {200, 100}, {0, 0}, {500, 400});
  check(clampedLeft.x == 0 && clampedLeft.y == 300);
  ImVec2 clampedRight = clamp_popup_position({490, 390}, {200, 100}, {0, 0}, {500, 400});
  check(clampedRight.x == 300 && clampedRight.y == 300);
  check(std::fabs(advance_playback_time(0.9f, 0.2f, 1.0f, 1.0f) - 0.1f) < 0.001f);

  const ImGuiWindowFlags lockedFlags = main_panel_window_flags(false);
  check((lockedFlags & ImGuiWindowFlags_NoMove) && (lockedFlags & ImGuiWindowFlags_NoResize) &&
        (lockedFlags & ImGuiWindowFlags_NoCollapse) && (lockedFlags & ImGuiWindowFlags_NoBringToFrontOnFocus));
  check((main_panel_window_flags(true) & ImGuiWindowFlags_NoMove) == 0);
  check((lockedFlags & ImGuiWindowFlags_NoDocking) &&
        (lockedFlags & ImGuiWindowFlags_NoSavedSettings));
  check(splitter_grab_width() == 10.0f);
  check(splitter_hairline_width() == 1.0f);
  check(clamp_flex_ratio(-0.5f, 0.2f, 0.8f) == 0.2f);
  check(clamp_flex_ratio(1.5f, 0.2f, 0.8f) == 0.8f);
  const float dragOrigin = 100.0f;
  const float dragExtent = 1000.0f;
  const float dragRatios[] = {
      splitter_ratio_from_pointer(300.0f, dragOrigin, dragExtent, 0.2f, 0.8f),
      splitter_ratio_from_pointer(400.0f, dragOrigin, dragExtent, 0.2f, 0.8f),
      splitter_ratio_from_pointer(500.0f, dragOrigin, dragExtent, 0.2f, 0.8f),
      splitter_ratio_from_pointer(650.0f, dragOrigin, dragExtent, 0.2f, 0.8f)};
  check(std::fabs(dragRatios[0] - 0.2f) < 0.001f);
  check(std::fabs(dragRatios[1] - 0.3f) < 0.001f);
  check(std::fabs(dragRatios[2] - 0.4f) < 0.001f);
  check(std::fabs(dragRatios[3] - 0.55f) < 0.001f);
  check(dragRatios[0] < dragRatios[1] && dragRatios[1] < dragRatios[2] &&
        dragRatios[2] < dragRatios[3]);
  check(splitter_ratio_from_pointer(50.0f, dragOrigin, dragExtent, 0.2f, 0.8f) == 0.2f);
  check(splitter_ratio_from_pointer(1200.0f, dragOrigin, dragExtent, 0.2f, 0.8f) == 0.8f);
  const float wideAvailable = 1920.0f - splitter_grab_width();
  const float narrowAvailable = 1280.0f - splitter_grab_width();
  const float widePane = flex_split_extent(wideAvailable, 0.76f, 260.0f);
  const float narrowPane = flex_split_extent(narrowAvailable, 0.76f, 260.0f);
  check(std::fabs(widePane / wideAvailable - 0.76f) < 0.001f);
  check(std::fabs(narrowPane / narrowAvailable - 0.76f) < 0.001f);
  check(widePane > narrowPane);
  check(flex_split_extent(500.0f, 0.95f, 180.0f) <= 320.0f + 0.001f);
  check(flex_split_extent(300.0f, 0.25f, 180.0f) == 150.0f);
  check(gizmo_drag_blocks_camera(true) && !gizmo_drag_blocks_camera(false));
  check(gizmo_hit_axis({2.0f, 8.0f, 7.0f}, 9.0f) == 0);
  check(gizmo_hit_axis({8.0f, 2.0f, 7.0f}, 9.0f) == 1);
  check(gizmo_hit_axis({8.0f, 7.0f, 2.0f}, 9.0f) == 2);
  check(apply_gizmo_axis_drag({0,0,0},0,2,TransformMode::Translate,false,1)[0] == 2);
  check(apply_gizmo_axis_drag({0,0,0},1,3,TransformMode::Translate,false,1)[1] == 3);
  check(apply_gizmo_axis_drag({0,0,0},2,4,TransformMode::Translate,false,1)[2] == 4);
  check(apply_gizmo_axis_drag({0,0,0},0,0.5f,TransformMode::Translate,true,1)[0] == 1);
  check(std::fabs(apply_gizmo_axis_drag({0,0,0},1,1,TransformMode::Rotate,false,1)[1]-1) < 0.001f);
  check(apply_gizmo_axis_drag({1,1,1},2,-4,TransformMode::Scale,false,1)[2] > 0.05f);
  check(gizmo_drag_commits(true,false) && !gizmo_drag_commits(true,true));
  SceneDoc gizmoDoc; gizmoDoc.reset(); int gizmoNode = gizmoDoc.add_node("Gizmo Box","Box");
  gizmoDoc.snapshot(); gizmoDoc.find(gizmoNode)->pos[0] = 2;
  check(gizmoDoc.undo_change() && gizmoDoc.find(gizmoNode)->pos[0] == 0);
  EditorApp gizmoApp;
  gizmoApp.snapshot();
  check(gizmoApp.sceneDirty && gizmoApp.doc.undoStack.size() == 1);
  check(double_click_target(true, true, false, false) == DoubleClickTarget::Inspector);
  check(double_click_target(true, false, false, false) == DoubleClickTarget::QuickContext);
  check(double_click_target(true, true, true, false) == DoubleClickTarget::None);
  check(double_click_target(true, true, false, true) == DoubleClickTarget::None);
  check(double_click_target(false, true, false, false) == DoubleClickTarget::None);
  check(dismiss_unpinned_context(true, false));
  check(!dismiss_unpinned_context(true, true));
  ImVec2 inspectorNearCursor = clamp_popup_position({470, 370}, {200, 100},
                                                     {0, 0}, {500, 400});
  check(inspectorNearCursor.x == 300 && inspectorNearCursor.y == 300);

  fleeb_plugin_registry_self_test(checks, failed);
#if defined(FLEEB_PLUGIN_ENET_ENABLED)
  fleeb_enet_plugin_self_test(checks, failed);
#endif
#if defined(FLEEB_PLUGIN_STEAMAUDIO_ENABLED)
  fleeb_steamaudio_plugin_self_test(checks, failed);
#endif
#if defined(FLEEB_PLUGIN_RIVE_ENABLED)
  fleeb_rive_plugin_self_test(checks, failed);
#endif

  {
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / "fleeb-assets-nav-test";
    const fs::path textures = root / "assets" / "textures";
    std::string current = (root / "assets").string() + "/";
    std::vector<std::string> history;
    check(StudioFilesystem::parent_folder(current, root) == StudioFilesystem::project_root(root));
    StudioFilesystem::navigate_to(current, history, textures, root);
    check(StudioFilesystem::normalized(current) == StudioFilesystem::normalized(textures));
    const fs::path parent = StudioFilesystem::parent_folder(current + "/", root);
    check(parent == StudioFilesystem::normalized(root / "assets"));
    StudioFilesystem::navigate_to(current, history, root / "models", root);
    StudioFilesystem::navigate_to(current, history, root / "assets", root);
    check(StudioFilesystem::navigate_back(current, history, root));
    check(StudioFilesystem::normalized(current) == StudioFilesystem::normalized(root / "models"));
    check(StudioFilesystem::navigate_back(current, history, root));
    check(StudioFilesystem::normalized(current) == StudioFilesystem::normalized(textures));
    check(StudioFilesystem::navigate_back(current, history, root));
    check(StudioFilesystem::normalized(current) == StudioFilesystem::normalized(root / "assets"));
    check(!StudioFilesystem::navigate_back(current, history, root));
    check(StudioFilesystem::clamp_to_root(root / ".." / "outside", root) == StudioFilesystem::project_root(root));
    const auto crumbs = StudioFilesystem::breadcrumbs(textures, root);
    check(crumbs.size() == 3 && crumbs.back() == StudioFilesystem::normalized(textures));
  }

  check(StudioTheme::tokens_valid());
  check(StudioTheme::tokens().panelBg.x > StudioTheme::tokens().windowBg.x);

  EditorApp app;
  check(app.projectDir == "templates/minimal_workspace" &&
        app.fsDir == "templates/minimal_workspace" &&
        std::string(app.scenePath) == "templates/minimal_workspace/scene.json" &&
        app.doc.nodes.size() == 1 && app.doc.nodes[0].name == "Root");
  check(app.showGrid && app.rightRailOpen && app.perspectiveView &&
        app.assetDrawerOpen && !app.outputDrawerOpen);
  check(app.cam.preset == CameraPreset::Perspective && app.cam.fov >= 50.0f &&
        app.cam.fov <= 55.0f);
  app.set_camera_preset(CameraPreset::Top);
  check(app.cam.topDown && !app.perspectiveView && app.cam.pitch > 1.5f);
  app.set_camera_preset(CameraPreset::Front);
  check(!app.cam.topDown && std::fabs(app.cam.yaw) < 0.001f);
  app.set_camera_preset(CameraPreset::Side);
  check(std::fabs(app.cam.yaw - 1.570796f) < 0.001f);
  app.set_camera_preset(CameraPreset::Isometric);
  check(!app.perspectiveView && app.cam.pitch > 0.5f);
  app.set_camera_preset(CameraPreset::Perspective);
  auto fly = camera_fly_delta(0.0f, 0.0f, 8.0f, 1.0f, 0.0f, 0.0f, 0.5f, false);
  check(std::fabs(fly[0]) < 0.001f && std::fabs(fly[1]) < 0.001f &&
        std::fabs(fly[2] + 4.0f) < 0.001f);

  float h0 = app.doc.height[32 * EditorApp::HM_SIZE + 32];
  app.apply_brush(32, 32);
  check(app.doc.height[32 * EditorApp::HM_SIZE + 32] > h0);
  app.brush = BrushKind::Lower;
  app.apply_brush(32, 32);
  check(app.doc.height[32 * EditorApp::HM_SIZE + 32] <= h0 + 0.0001f);
  app.animTime = 0.5f;
  check(app.doc.duration > app.animTime);

  SceneDoc playerChoiceScene;
  playerChoiceScene.reset();
  const int selectedBox = playerChoiceScene.add_node("Selected Box", "Box");
  const int namedHero = playerChoiceScene.add_node("Hero", "Box");
  PlaySession playerChoice;
  playerChoice.start(playerChoiceScene, selectedBox);
  check(playerChoice.activeNode == namedHero);

  EditorApp playTest;
  playTest.doc.reset();
  const int playerId = playTest.doc.add_node("Player", "Box");
  Node *player = playTest.doc.find(playerId);
  player->pos[0] = 1.0f; player->pos[2] = 2.0f;
  player->rot[1] = 15.0f; player->scale[0] = 1.25f;
  const float savedPosition[3] = {player->pos[0], player->pos[1], player->pos[2]};
  const float savedRotation[3] = {player->rot[0], player->rot[1], player->rot[2]};
  const float savedScale[3] = {player->scale[0], player->scale[1], player->scale[2]};
  playTest.selected = playerId;
  playTest.sceneDirty = true;
  playTest.transform = TransformMode::Translate;
  playTest.contextInspectorOpen = true;
  playTest.contextInspectorPinned = true;
  playTest.start_play();
  check(playTest.playing && playTest.playSession.active &&
        playTest.playSession.activeNode == playerId);
  check(playTest.transform == TransformMode::Select &&
        !playTest.contextInspectorOpen && !playTest.quickContextOpen);
  PlayInput drive;
  drive.forward = true;
  playTest.advance_play(drive, PlaySession::fixedStep);
  check(playTest.doc.find(playerId)->pos[2] < savedPosition[2] &&
        playTest.playSession.elapsed > 0.0f);
  drive = PlayInput{};
  drive.jump = true;
  playTest.advance_play(drive, PlaySession::fixedStep);
  check(playTest.doc.find(playerId)->pos[1] > 0.0f);
  drive.jump = false;
  for (int frame = 0; frame < 120; ++frame)
    playTest.advance_play(drive, PlaySession::fixedStep);
  check(playTest.doc.find(playerId)->pos[1] == 0.0f);
  playTest.stop_play();
  const Node *restoredPlayer = playTest.doc.find(playerId);
  check(!playTest.playing && restoredPlayer &&
        restoredPlayer->pos[0] == savedPosition[0] &&
        restoredPlayer->pos[1] == savedPosition[1] &&
        restoredPlayer->pos[2] == savedPosition[2] &&
        restoredPlayer->rot[0] == savedRotation[0] &&
        restoredPlayer->rot[1] == savedRotation[1] &&
        restoredPlayer->rot[2] == savedRotation[2] &&
        restoredPlayer->scale[0] == savedScale[0] &&
        restoredPlayer->scale[1] == savedScale[1] &&
        restoredPlayer->scale[2] == savedScale[2]);
  check(playTest.sceneDirty && playTest.selected == playerId &&
        playTest.transform == TransformMode::Translate &&
        playTest.contextInspectorOpen && playTest.contextInspectorPinned);

  EditorApp emptyPlayTest;
  emptyPlayTest.doc.reset();
  emptyPlayTest.cam.target[0] = 3.0f;
  const std::string emptySceneBeforePlay = emptyPlayTest.doc.to_json();
  emptyPlayTest.start_play();
  check(emptyPlayTest.playing && emptyPlayTest.playSession.cameraFallback &&
        emptyPlayTest.playSession.activeNode == 0);
  PlayInput cameraMove;
  cameraMove.forward = true;
  emptyPlayTest.advance_play(cameraMove, PlaySession::fixedStep);
  check(emptyPlayTest.doc.viewTarget[2] < 0.0f);
  emptyPlayTest.stop_play();
  check(!emptyPlayTest.playing && !emptyPlayTest.sceneDirty &&
        emptyPlayTest.doc.to_json() == emptySceneBeforePlay &&
        emptyPlayTest.cam.target[0] == 3.0f);

  SceneDoc city = CityWalk::make_scene();
  int buildingCount = 0, lampCount = 0; bool street = false, validBounds = true;
  for (const Node &node : city.nodes) {
    if (node.name.find("Building ") == 0 && node.name.find("cornice") == std::string::npos && node.name.find("window") == std::string::npos) ++buildingCount;
    if (node.type == "Light" && node.name.find("Warm streetlamp") == 0) ++lampCount;
    if (node.name.find("Asphalt intersection") == 0) street = true;
    for (int axis=0;axis<3;++axis) if (!std::isfinite(node.pos[axis]) || !std::isfinite(node.scale[axis])) validBounds = false;
  }
  check(buildingCount == 8 && lampCount == 4 && street && validBounds);
  auto namedNode = [](const SceneDoc &scene, const std::string &name) -> const Node * {
    for (const Node &node : scene.nodes) if (node.name == name) return &node;
    return nullptr;
  };
  for (int i=1;i<=8;++i) {
    const std::string prefix = "Building " + std::to_string(i);
    const Node *building = namedNode(city, prefix);
    const Node *cornice = namedNode(city, prefix + " cornice");
    const Node *window = namedNode(city, prefix + " window band");
    check(building && cornice && std::fabs((cornice->pos[1]-0.7f*cornice->scale[1]) -
          (building->pos[1]+0.7f*building->scale[1])) < 0.001f);
    check(building && window && window->pos[2]-0.7f*window->scale[2] >
          building->pos[2]+0.7f*building->scale[2]+0.039f);
  }
  const Node *asphalt = namedNode(city, "Asphalt intersection");
  const Node *westWalk = namedNode(city, "West sidewalk");
  check(asphalt && std::fabs(asphalt->pos[1]+0.7f*asphalt->scale[1]-0.02f)<0.001f);
  check(westWalk && std::fabs(westWalk->pos[1]-0.7f*westWalk->scale[1]-0.02f)<0.001f &&
        std::fabs(westWalk->pos[1]+0.7f*westWalk->scale[1]-0.18f)<0.001f);
  SceneDoc loadedCity;
  check(loadedCity.load_json("templates/city_walk_test/scene.json", &err) &&
        loadedCity.nodes.size() >= 35 && loadedCity.find(loadedCity.nodes.back().id) != nullptr);
  for (int i=1;i<=8;++i) {
    const std::string prefix = "Building " + std::to_string(i);
    const Node *building = namedNode(loadedCity, prefix);
    const Node *cornice = namedNode(loadedCity, prefix + " cornice");
    const Node *window = namedNode(loadedCity, prefix + " window band");
    check(building && cornice && std::fabs((cornice->pos[1]-0.7f*cornice->scale[1]) -
          (building->pos[1]+0.7f*building->scale[1])) < 0.001f);
    check(building && window && window->pos[2]-0.7f*window->scale[2] >
          building->pos[2]+0.7f*building->scale[2]+0.039f);
  }
  for (const auto &direction : {std::array<float,3>{0,1,0}, {1,0,0}, {0,-1,0}}) {
    auto color = CityWalk::procedural_sky(direction[0], direction[1], direction[2]);
    check(std::all_of(color.begin(), color.end(), [](float value) { return std::isfinite(value) && value >= 0 && value <= 1; }));
  }
  const fs::path badHdr = fs::temp_directory_path() / "dagor_studio_bad_environment.hdr";
  { std::ofstream out(badHdr, std::ios::binary); out << "not an hdr"; }
  std::vector<CityWalk::Rgb> hdrPixels; int hdrWidth=0, hdrHeight=0; std::string hdrError;
  check(!CityWalk::load_radiance_hdr(badHdr.string(), hdrPixels, hdrWidth, hdrHeight, &hdrError) &&
        !hdrError.empty() && hdrPixels.empty());
  fs::remove(badHdr);
  SceneDoc collisionScene = CityWalk::make_scene();
  int collisionPlayer = 0;
  for (const Node &node : collisionScene.nodes) if (node.name == "Player") collisionPlayer=node.id;
  PlaySession collisionPlay; collisionPlay.start(collisionScene, collisionPlayer);
  Node *walker = collisionScene.find(collisionPlayer);
  walker->pos[0] = -13.0f; walker->pos[1] = 0.9f; walker->pos[2] = -6.5f;
  PlayInput intoWall; intoWall.forward = true; intoWall.right = true;
  bool collisionStayedOutside = true;
  for (int frame=0;frame<90;++frame) {
    collisionPlay.step(collisionScene, intoWall, 0.0f, PlaySession::fixedStep);
    const Node *probe = collisionScene.find(collisionPlayer);
    const Node *building = nullptr;
    for (const Node &node : collisionScene.nodes) if (node.name == "Building 1") building=&node;
    if (probe && building) {
      const bool overlapX = probe->pos[0] + 0.38f > building->pos[0] - building->scale[0]*0.7f && probe->pos[0] - 0.38f < building->pos[0] + building->scale[0]*0.7f;
      const bool overlapZ = probe->pos[2] + 0.38f > building->pos[2] - building->scale[2]*0.7f && probe->pos[2] - 0.38f < building->pos[2] + building->scale[2]*0.7f;
      if (overlapX && overlapZ) collisionStayedOutside = false;
    }
  }
  const Node *walked = collisionScene.find(collisionPlayer);
  check(walked && collisionStayedOutside && walked->pos[0] > -13.0f);

  std::printf("Fleeb Studio self-test: %s (%d checks)\n", failed ? "FAIL" : "PASS", checks);
  return failed ? 1 : 0;
}
