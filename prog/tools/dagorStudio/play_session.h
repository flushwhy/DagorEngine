#pragma once

#include "scene_doc.h"

struct PlayInput {
  bool forward = false;
  bool backward = false;
  bool left = false;
  bool right = false;
  bool jump = false;
  bool sprint = false;
};

struct PlaySession {
  static constexpr float fixedStep = 1.0f / 60.0f;
  bool active = false;
  bool cameraFallback = false;
  int activeNode = 0;
  float accumulator = 0.0f;
  float elapsed = 0.0f;
  float verticalVelocity = 0.0f;
  float fps = 60.0f;
  float frameTimeMs = 16.67f;
  bool jumpWasDown = false;

  void start(SceneDoc &scene, int selected);
  void step(SceneDoc &scene, const PlayInput &input, float cameraYaw,
            float frameSeconds);
};
