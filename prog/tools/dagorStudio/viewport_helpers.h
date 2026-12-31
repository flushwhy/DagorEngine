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
