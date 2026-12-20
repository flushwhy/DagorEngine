#include "editor_app.h"

#include <debug/dag_assert.h>

// Standalone target links no Dagor kernel; a null handler keeps G_ASSERT a cheap no-op.
bool (*dgs_assertion_handler)(bool, const char *, int, const char *, const char *, const char *,
  const DagorSafeArg *, int) = nullptr;

#include <raylib.h>
#include <rlgl.h>
#include <imgui_internal.h>

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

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
  va_end(ap);
}

void EditorApp::output(const char *fmt, ...)
{
  va_list ap;
  va_start(ap, fmt);
  log_v(outputLogs, fmt, ap);
  va_end(ap);
}

void EditorApp::asset_log(const char *fmt, ...)
{
  va_list ap;
  va_start(ap, fmt);
  log_v(assetLogs, fmt, ap);
  va_end(ap);
}

void EditorApp::snapshot()
{
  doc.snapshot();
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
    std::snprintf(scenePath, sizeof(scenePath), "%s", file.c_str());
    log("opened %s (%d nodes)", file.c_str(), (int)doc.nodes.size());
  } else {
    log("open failed: %s", err.c_str());
  }
}

void EditorApp::save_scene(const std::string &file)
{
  std::string err;
  if (doc.save_json(file, &err)) {
    std::snprintf(scenePath, sizeof(scenePath), "%s", file.c_str());
    log("saved %s", file.c_str());
  } else {
    log("save failed: %s", err.c_str());
  }
}

void EditorApp::reset_height()
{
  height.assign(HM_SIZE * HM_SIZE, 0.5f);
  layer.assign(HM_SIZE * HM_SIZE, 0.0f);
}

void EditorApp::apply_brush(int cx, int cy)
{
  if (height.empty()) return;
  float r = std::max(1.0f, brushRadius);
  float step = brushStrength * 0.035f;
  for (int y = cy - (int)r; y <= cy + (int)r; ++y) {
    for (int x = cx - (int)r; x <= cx + (int)r; ++x) {
      if (x < 0 || y < 0 || x >= HM_SIZE || y >= HM_SIZE) continue;
      float dx = (float)(x - cx), dy = (float)(y - cy);
      float d = std::sqrt(dx * dx + dy * dy);
      if (d > r) continue;
      float w = std::pow(1.0f - d / r, std::max(0.1f, brushFalloff));
      float &h = height[y * HM_SIZE + x];
      float &l = layer[y * HM_SIZE + x];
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
              sum += height[sy * HM_SIZE + sx];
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

void EditorApp::launch_game()
{
  namespace fs = std::filesystem;
  fs::path project(projectDir);
  fs::path repo = project.parent_path().parent_path();
  if (repo.empty()) repo = ".";
#if defined(_WIN32)
  fs::path exe = repo / "build/windows/x64/release/black_powder.exe";
#else
  fs::path exe = repo / "build/linux/x86_64/release/black_powder";
#endif
  if (!fs::exists(exe)) {
    output("play failed: %s not built", exe.string().c_str());
    return;
  }
  std::string cmd;
#if defined(_WIN32)
  cmd = "start \"Dagor Studio - game\" /D \"" + project.string() + "\" \"" + exe.string() + "\"";
#else
  cmd = "(cd \"" + project.string() + "\" && \"" + exe.string() + "\") &";
#endif
  int rc = std::system(cmd.c_str());
  output("F5 play: %s (system rc=%d)", exe.string().c_str(), rc);
}

//------------------------------------------------------------ imgui glue ----
static void setup_style()
{
  ImGui::StyleColorsDark();
  ImGuiStyle &s = ImGui::GetStyle();
  s.WindowRounding = 4.0f;
  s.FrameRounding = 3.0f;
  s.GrabRounding = 3.0f;
  s.ItemSpacing = ImVec2(7, 5);
  s.WindowPadding = ImVec2(9, 8);
  s.Colors[ImGuiCol_WindowBg] = ImVec4(0.070f, 0.078f, 0.086f, 1.0f);
  s.Colors[ImGuiCol_ChildBg] = ImVec4(0.055f, 0.062f, 0.070f, 1.0f);
  s.Colors[ImGuiCol_FrameBg] = ImVec4(0.115f, 0.125f, 0.135f, 1.0f);
  s.Colors[ImGuiCol_Header] = ImVec4(0.170f, 0.230f, 0.270f, 1.0f);
  s.Colors[ImGuiCol_HeaderHovered] = ImVec4(0.230f, 0.310f, 0.360f, 1.0f);
  s.Colors[ImGuiCol_Button] = ImVec4(0.160f, 0.180f, 0.200f, 1.0f);
  s.Colors[ImGuiCol_ButtonHovered] = ImVec4(0.240f, 0.290f, 0.330f, 1.0f);
  s.Colors[ImGuiCol_Tab] = ImVec4(0.100f, 0.110f, 0.120f, 1.0f);
  s.Colors[ImGuiCol_TabSelected] = ImVec4(0.220f, 0.330f, 0.400f, 1.0f);
  s.Colors[ImGuiCol_DockingEmptyBg] = ImVec4(0.045f, 0.050f, 0.055f, 1.0f);
}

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
  io.DisplayFramebufferScale = ImVec2(1, 1);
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
  if (std::getenv("DAGOR_STUDIO_DIAG") && ++renderDiag <= 4) {
    std::printf("diag render start lists=%d\n", dd->CmdListsCount);
    fflush(stdout);
  }
  rlDisableDepthTest();
  int screenH = GetScreenHeight();
  for (int i = 0; i < dd->CmdListsCount; ++i) {
    const ImDrawList *dl = dd->CmdLists[i];
    const ImDrawVert *vb = dl->VtxBuffer.Data;
    const ImDrawIdx *ib = dl->IdxBuffer.Data;
    for (const ImDrawCmd &cmd : dl->CmdBuffer) {
      if (cmd.UserCallback) {
        cmd.UserCallback(dl, &cmd);
        continue;
      }
      int sx = (int)cmd.ClipRect.x;
      int sy = screenH - (int)cmd.ClipRect.w;
      int sw = (int)(cmd.ClipRect.z - cmd.ClipRect.x);
      int sh = (int)(cmd.ClipRect.w - cmd.ClipRect.y);
      if (sw <= 0 || sh <= 0) continue;
      rlEnableScissorTest();
      rlScissor(sx, sy, sw, sh);

      unsigned int tex = (unsigned int)(size_t)cmd.GetTexID();
      rlSetTexture(tex);
      rlBegin(RL_TRIANGLES);
      for (unsigned int e = 0; e < cmd.ElemCount; e += 3) {
        const ImDrawVert &a = vb[ib[cmd.IdxOffset + e + 0]];
        const ImDrawVert &b = vb[ib[cmd.IdxOffset + e + 1]];
        const ImDrawVert &c = vb[ib[cmd.IdxOffset + e + 2]];
        rlTexCoord2f(a.uv.x, a.uv.y); rlColor4ub(a.col & 255, (a.col >> 8) & 255, (a.col >> 16) & 255, a.col >> 24); rlVertex2f(a.pos.x, a.pos.y);
        rlTexCoord2f(b.uv.x, b.uv.y); rlColor4ub(b.col & 255, (b.col >> 8) & 255, (b.col >> 16) & 255, b.col >> 24); rlVertex2f(b.pos.x, b.pos.y);
        rlTexCoord2f(c.uv.x, c.uv.y); rlColor4ub(c.col & 255, (c.col >> 8) & 255, (c.col >> 16) & 255, c.col >> 24); rlVertex2f(c.pos.x, c.pos.y);
      }
      rlEnd();
      rlDisableScissorTest();
    }
  }
  if (std::getenv("DAGOR_STUDIO_DIAG") && renderDiag <= 4) {
    std::printf("diag render end\n");
    fflush(stdout);
  }
  rlDrawRenderBatchActive();
  rlEnableDepthTest();
}

static void setup_dock(EditorApp &app, ImGuiID dockspace)
{
  if (app.dockReady) return;
  ImGui::DockBuilderRemoveNode(dockspace);
  ImGui::DockBuilderAddNode(dockspace, ImGuiDockNodeFlags_DockSpace);
  ImGui::DockBuilderSetNodeSize(dockspace, ImGui::GetMainViewport()->Size);

  ImGuiID center = dockspace;
  ImGuiID left = ImGui::DockBuilderSplitNode(center, ImGuiDir_Left, 0.21f, nullptr, &center);
  ImGuiID right = ImGui::DockBuilderSplitNode(center, ImGuiDir_Right, 0.24f, nullptr, &center);
  ImGuiID bottom = ImGui::DockBuilderSplitNode(center, ImGuiDir_Down, 0.23f, nullptr, &center);

  ImGui::DockBuilderDockWindow("Scene Tree", left);
  ImGui::DockBuilderDockWindow("FileSystem", left);
  ImGui::DockBuilderDockWindow("Inspector", right);
  ImGui::DockBuilderDockWindow("Viewport", center);
  ImGui::DockBuilderDockWindow("Landscape", center);
  ImGui::DockBuilderDockWindow("Animation", center);
  ImGui::DockBuilderDockWindow("Console", bottom);
  ImGui::DockBuilderFinish(dockspace);
  app.dockReady = true;
}

static void handle_shortcuts(EditorApp &app)
{
  if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_N)) {
    app.snapshot();
    app.doc.reset();
    app.selected = 1;
    app.log("new scene");
  }
  if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_O)) app.open_scene(app.scenePath);
  if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_S)) app.save_scene(app.scenePath);
  if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Z)) app.undo();
  if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Y)) app.redo();
  if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_1)) app.workspace = Workspace::Scene;
  if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_2)) app.workspace = Workspace::Landscape;
  if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_3)) app.workspace = Workspace::Animation;

  if (ImGui::IsKeyPressed(ImGuiKey_F5)) app.launch_game();
  if (ImGui::IsKeyPressed(ImGuiKey_T) && !ImGui::GetIO().KeyMods) app.transform = TransformMode::Translate;
  if (ImGui::IsKeyPressed(ImGuiKey_R) && !ImGui::GetIO().KeyMods) app.transform = TransformMode::Rotate;
  if (ImGui::IsKeyPressed(ImGuiKey_S) && !ImGui::GetIO().KeyMods) app.transform = TransformMode::Scale;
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
  SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_MSAA_4X_HINT);
  InitWindow(1600, 900, "Dagor Studio - Phase 1");
  SetTargetFPS(60);

  ImGui::CreateContext();
  setup_style();
  ImGuiIO &io = ImGui::GetIO();
  io.ConfigFlags |= ImGuiConfigFlags_DockingEnable | ImGuiConfigFlags_NavEnableKeyboard;
  io.ConfigDockingWithShift = false;
  io.BackendPlatformName = "raylib";
  io.BackendRendererName = "rlgl";
  io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
  app.log("Dagor Studio ready - default project: %s", app.projectDir.c_str());

  while (!WindowShouldClose()) {
    feed_input();
    ImGui::NewFrame();
    handle_shortcuts(app);
    if (app.animPlaying && app.clip >= 0 && app.clip < (int)app.clips.size()) {
      app.animTime += io.DeltaTime;
      float dur = app.clips[app.clip].duration;
      if (app.animTime > dur) app.animTime -= dur;
    }

    draw_top_bar(app);
    ImGuiID dockspace = ImGui::DockSpaceOverViewport(
        0, ImGui::GetMainViewport(), ImGuiDockNodeFlags_PassthruCentralNode);
    setup_dock(app, dockspace);

    draw_scene_tree_panel(app);
    draw_inspector_panel(app);
    draw_filesystem_panel(app);
    if (app.workspace == Workspace::Scene) draw_viewport_panel(app);
    else if (app.workspace == Workspace::Landscape) draw_landscape_panel(app);
    else draw_animation_panel(app);
    draw_console_panel(app);

    if (std::getenv("DAGOR_STUDIO_DIAG"))
      for (ImGuiWindow *w : ImGui::GetCurrentContext()->Windows)
        std::printf("diag win %s active=%d hidden=%d collapsed=%d drawcmds=%d\n", w->Name,
                    (int)w->Active, (int)w->Hidden, (int)w->Collapsed,
                    (int)w->DrawList->CmdBuffer.size());
    ImGui::Render();
    const ImDrawData *dd = ImGui::GetDrawData();
    printf("DisplaySize: %.0f %.0f\n", dd->DisplaySize.x, dd->DisplaySize.y);
    printf("Fonts TexID: %p\n", (void*)ImGui::GetIO().Fonts->GetTexID());
    printf("CmdLists: %d\n", dd->CmdListsCount);
    int totalVtx = 0;
    for (int i = 0; i < dd->CmdListsCount; ++i) totalVtx += dd->CmdLists[i]->VtxBuffer.size();
    printf("TotalVtx: %d\n", totalVtx);
    update_textures(const_cast<ImDrawData*>(dd));
    static int diagFrame = 0;
    if (++diagFrame == 3 && std::getenv("DAGOR_STUDIO_DIAG")) {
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
    if (std::getenv("DAGOR_STUDIO_DIAG")) DrawRectangle(100, 100, 200, 200, RED);
    EndDrawing();
  }

  ImGui::DestroyContext();
  CloseWindow();
  return 0;
}

int editor_self_test()
{
  int checks = 0, failed = 0;
  auto check = [&](bool ok) { ++checks; if (!ok) ++failed; };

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
  fs::remove(tmp);

  EditorApp app;
  float h0 = app.height[32 * EditorApp::HM_SIZE + 32];
  app.apply_brush(32, 32);
  check(app.height[32 * EditorApp::HM_SIZE + 32] > h0);
  app.brush = BrushKind::Lower;
  app.apply_brush(32, 32);
  check(app.height[32 * EditorApp::HM_SIZE + 32] <= h0 + 0.0001f);
  app.animTime = 0.5f;
  app.clip = 1;
  check(app.clips[app.clip].duration > app.animTime);

  std::printf("dagor-studio self-test: %s (%d checks)\n", failed ? "FAIL" : "PASS", checks);
  return failed ? 1 : 0;
}
