#pragma once

#include <algorithm>
#include <array>
#include <cmath>

#include <imgui.h>

// The input point is relative to the camera target; the result is in screen pixels.
inline ImVec2 project_viewport_point(ImVec2 center, float scale, float cosYaw,
                                     float sinYaw, float cosPitch, float sinPitch,
                                     const std::array<float, 3> &point, float *depth = nullptr)
{
  float horizontal = point[0] * cosYaw - point[2] * sinYaw;
  float depthAlongView = point[0] * sinYaw + point[2] * cosYaw;
  if (depth) *depth = cosPitch * depthAlongView + sinPitch * point[1];
  return {center.x + horizontal * scale,
          center.y + (sinPitch * depthAlongView - cosPitch * point[1]) * scale};
}



inline ImGuiWindowFlags main_panel_window_flags(bool unlocked)
{
  if (unlocked) return ImGuiWindowFlags_NoCollapse;
  return ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
         ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoBringToFrontOnFocus |
         ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoSavedSettings;
}
inline constexpr float splitter_grab_width() { return 10.0f; }
inline constexpr float splitter_hairline_width() { return 1.0f; }
inline constexpr float minimum_flex_pane() { return 180.0f; }
inline float clamp_flex_ratio(float ratio, float minimum, float maximum)
{
  return std::clamp(ratio, minimum, maximum);
}
inline float splitter_ratio_from_pointer(float pointer, float origin,
                                         float extent, float minimum, float maximum)
{
  if (extent <= 0.0f) return minimum;
  return std::clamp((pointer - origin) / extent, minimum, maximum);
}
inline float flex_split_extent(float available, float ratio,
                               float minimumPane = minimum_flex_pane())
{
  if (available <= minimumPane * 2.0f) return available * 0.5f;
  const float minRatio = minimumPane / available;
  return available * clamp_flex_ratio(ratio, minRatio, 1.0f - minRatio);
}
inline float flex_ratio_from_extent(float extent, float available,
                                    float minimumPane = minimum_flex_pane())
{
  if (available <= 0.0f) return 0.5f;
  return clamp_flex_ratio(extent / available, minimumPane / available,
                          1.0f - minimumPane / available);
}

inline bool gizmo_drag_blocks_camera(bool active) { return active; }

inline constexpr int shading_mode_count() { return 4; }
inline ShadingMode next_shading_mode(ShadingMode mode)
{
  return static_cast<ShadingMode>((static_cast<int>(mode) + 1) % shading_mode_count());
}
inline constexpr int matcap_preset_count() { return 4; }
inline std::array<float, 3> matcap_rgb(MatCapPreset preset,
                                      std::array<float, 3> normal)
{
  auto norm = [](std::array<float, 3> v) {
    float length = std::sqrt(v[0]*v[0] + v[1]*v[1] + v[2]*v[2]);
    if (length < 0.00001f) return std::array<float, 3>{0.0f, 0.0f, 1.0f};
    return std::array<float, 3>{v[0]/length, v[1]/length, v[2]/length};
  };
  normal = norm(normal);
  std::array<float, 3> base{};
  switch (preset) {
    case MatCapPreset::CoolSlate: base = {0.31f, 0.39f, 0.48f}; break;
    case MatCapPreset::WarmTerracotta: base = {0.62f, 0.31f, 0.22f}; break;
    case MatCapPreset::AgedBrass: base = {0.48f, 0.38f, 0.19f}; break;
    default: base = {0.53f, 0.51f, 0.47f}; break;
  }
  const std::array<float, 3> key = norm({-0.38f, 0.58f, 0.72f});
  float diffuse = std::max(0.0f, normal[0]*key[0] + normal[1]*key[1] + normal[2]*key[2]);
  float highlight = std::exp(-((normal[0]+0.22f)*(normal[0]+0.22f)*8.0f +
                               (normal[1]-0.48f)*(normal[1]-0.48f)*10.0f +
                               (normal[2]-0.86f)*(normal[2]-0.86f)*5.0f));
  float rim = std::pow(std::clamp(1.0f - std::fabs(normal[2]), 0.0f, 1.0f), 2.4f);
  float back = std::clamp(-normal[2], 0.0f, 1.0f);
  float metal = preset == MatCapPreset::AgedBrass ? 1.0f : 0.0f;
  std::array<float, 3> result{};
  for (int i = 0; i < 3; ++i) {
    float hemisphere = 0.70f + 0.25f * diffuse + 0.07f * normal[1] - 0.10f * back;
    float specular = highlight * (metal ? 0.46f : 0.34f);
    float rimTint = rim * (i == 2 ? 0.19f : 0.13f);
    result[i] = std::clamp(base[i] * hemisphere + specular + rimTint, 0.0f, 1.0f);
  }
  return result;
}
inline float contact_shadow_alpha(float height)
{
  return 42.0f * std::exp(-std::max(0.0f, height) * 0.72f);
}
inline float contact_shadow_footprint(float scale)
{
  return std::clamp(std::fabs(scale) * 0.75f, 0.2f, 2.0f);
}

inline int gizmo_hit_axis(const std::array<float, 3> &distances, float threshold)
{
  int axis = -1;
  float nearest = threshold;
  for (int i = 0; i < 3; ++i) if (distances[i] < nearest) { nearest = distances[i]; axis = i; }
  return axis;
}
inline std::array<float, 3> apply_gizmo_axis_drag(std::array<float, 3> value,
    int axis, float amount, TransformMode mode, bool gridSnap, float gridStep)
{
  if (axis < 0 || axis > 2) return value;
  if (mode == TransformMode::Rotate) value[axis] += amount;
  else if (mode == TransformMode::Scale) value[axis] = std::max(0.06f, value[axis] + amount);
  else {
    value[axis] += amount;
    if (gridSnap) { float step = std::max(0.001f, gridStep); value[axis] = std::round(value[axis] / step) * step; }
  }
  return value;
}
inline bool gizmo_drag_commits(bool wasActive, bool isActive) { return wasActive && !isActive; }

enum class DoubleClickTarget { None, Inspector, QuickContext };

inline DoubleClickTarget double_click_target(bool doubleClicked, bool objectHit,
                                             bool altDown, bool shiftDown)
{
  if (!doubleClicked || altDown || shiftDown) return DoubleClickTarget::None;
  return objectHit ? DoubleClickTarget::Inspector : DoubleClickTarget::QuickContext;
}

inline bool dismiss_unpinned_context(bool escapePressed, bool pinned)
{
  return escapePressed && !pinned;
}

inline ImVec2 clamp_popup_position(ImVec2 desired, ImVec2 popupSize,
                                   ImVec2 boundsMin, ImVec2 boundsMax)
{
  float maxX = std::max(boundsMin.x, boundsMax.x - popupSize.x);
  float maxY = std::max(boundsMin.y, boundsMax.y - popupSize.y);
  return {std::clamp(desired.x, boundsMin.x, maxX),
          std::clamp(desired.y, boundsMin.y, maxY)};
}

// Convert camera depth into a stable perspective pixel scale.
inline float camera_perspective_scale(float viewportHeight, float fovDegrees,
                                     float cameraDistance, float viewDepth)
{
  constexpr float pi = 3.14159265358979323846f;
  float halfFov = std::clamp(fovDegrees, 10.0f, 120.0f) * pi / 360.0f;
  float focalLength = viewportHeight / (2.0f * std::tan(halfFov));
  float depth = std::max(0.5f, cameraDistance - viewDepth);
  return focalLength / depth;
}

// Move the orbit target in camera-right and camera-up directions.
inline std::array<float, 3> camera_pan_delta(float yaw, float pitch,
                                             float unitsPerPixel, float dragX, float dragY)
{
  float rightX = std::cos(yaw);
  float rightZ = -std::sin(yaw);
  float upX = -std::sin(yaw) * std::sin(pitch);
  float upY = std::cos(pitch);
  float upZ = -std::cos(yaw) * std::sin(pitch);
  return {(-dragX * rightX + dragY * upX) * unitsPerPixel,
          dragY * upY * unitsPerPixel,
          (-dragX * rightZ + dragY * upZ) * unitsPerPixel};
}

inline float advance_playback_time(float time, float delta, float speed, float duration)
{
  float safeDuration = std::max(0.01f, duration);
  float nextTime = time + std::max(0.0f, delta) * std::max(0.0f, speed);
  return std::fmod(nextTime, safeDuration);
}

inline std::array<float, 3> camera_fly_delta(float yaw, float pitch, float speed,
                                             float forward, float right, float vertical,
                                             float deltaTime, bool sprint)
{
  float sprintScale = sprint ? 3.0f : 1.0f;
  float distance = speed * sprintScale * std::max(0.0f, deltaTime);
  // W moves toward the orbit target, opposite the camera position offset.
  float forwardX = -std::sin(yaw) * std::cos(pitch);
  float forwardY = -std::sin(pitch);
  float forwardZ = -std::cos(yaw) * std::cos(pitch);
  float rightX = std::cos(yaw);
  float rightZ = -std::sin(yaw);
  return {(forwardX * forward + rightX * right) * distance,
          (forwardY * forward + vertical) * distance,
          (forwardZ * forward + rightZ * right) * distance};
}

inline constexpr std::array<std::array<int, 2>, 12> box_outer_edge_indices{{
    {{0, 1}}, {{2, 3}}, {{4, 5}}, {{6, 7}},
    {{0, 2}}, {{1, 3}}, {{4, 6}}, {{5, 7}},
    {{0, 4}}, {{1, 5}}, {{2, 6}}, {{3, 7}},
}};

inline constexpr int box_outer_edge_count()
{
  return static_cast<int>(box_outer_edge_indices.size());
}

struct CameraInputState {
  bool canvasHovered = false;
  bool canvasActive = false;
  bool viewportFocused = false;
  bool otherWindowHovered = false;
  bool wantTextInput = false;
  bool wantCaptureMouse = false; // Deliberately ignored for the active viewport canvas.
  bool leftDown = false;
  bool rightDown = false;
  bool middleDown = false;
  bool altDown = false;
  bool shiftDown = false;
  bool hasWheel = false;
};

struct CameraInputActions {
  bool canvasInput = false;
  bool keyboardInput = false;
  bool orbit = false;
  bool pan = false;
  bool zoomDrag = false;
  bool fly = false;
  bool wheelZoom = false;
};

// Canvas hover/active is the authority for pointer input. Do not consult
// WantCaptureMouse here: ImGui correctly sets it while the canvas is hovered.
inline CameraInputActions camera_input_actions(const CameraInputState &state)
{
  CameraInputActions actions;
  actions.canvasInput = (state.canvasHovered || state.canvasActive) &&
                        !state.otherWindowHovered;
  actions.keyboardInput = (state.canvasHovered || state.viewportFocused) &&
                          !state.wantTextInput && !state.otherWindowHovered;
  actions.orbit = actions.canvasInput && state.rightDown && !state.altDown;
  actions.pan = actions.canvasInput && (state.middleDown ||
      (state.leftDown && state.altDown && state.shiftDown));
  actions.zoomDrag = actions.canvasInput && state.rightDown && state.altDown;
  actions.fly = actions.keyboardInput && state.rightDown && !state.altDown;
  actions.wheelZoom = actions.canvasInput && state.hasWheel;
  if (actions.canvasInput && state.leftDown && state.altDown && !state.shiftDown &&
      !state.rightDown)
    actions.orbit = true;
  return actions;
}

inline std::array<float, 2> camera_orbit_delta(float yaw, float pitch,
                                               float dragX, float dragY)
{
  constexpr float pitchMin = 0.08f;
  constexpr float pitchMax = 1.48f;
  return {yaw - dragX * 0.008f,
          std::clamp(pitch + dragY * 0.006f, pitchMin, pitchMax)};
}

inline float camera_zoom_distance(float distance, float wheelDelta)
{
  return std::clamp(distance * std::exp(-wheelDelta * 0.12f), 0.75f, 500.0f);
}
