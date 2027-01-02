#include "play_session.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <string>

namespace {
std::string lower_name(const std::string &value)
{
  std::string result = value;
  for (char &character : result)
    character = (char)std::tolower((unsigned char)character);
  return result;
}

bool is_player_name(const Node &node)
{
  const std::string name = lower_name(node.name);
  return name == "player" || name == "hero" || name == "character";
}

bool is_playable_object(const Node &node)
{
  return node.id != 1 && node.type != "Light" && node.type != "Camera";
}
}

void PlaySession::start(SceneDoc &scene, int selected)
{
  active = true;
  cameraFallback = false;
  activeNode = 0;
  accumulator = elapsed = verticalVelocity = 0.0f;
  jumpWasDown = false;

  for (const Node &node : scene.nodes) {
    if (is_playable_object(node) && is_player_name(node)) {
      activeNode = node.id;
      break;
    }
  }
  if (activeNode == 0) {
    const Node *chosen = scene.find(selected);
    if (chosen && is_playable_object(*chosen))
      activeNode = chosen->id;
  }
  if (activeNode == 0) {
    for (const Node &node : scene.nodes) {
      if (is_playable_object(node)) {
        activeNode = node.id;
        break;
      }
    }
  }
  cameraFallback = activeNode == 0;
}

void PlaySession::step(SceneDoc &scene, const PlayInput &input,
                       float cameraYaw, float frameSeconds)
{
  if (!active) return;
  const float frameTime = std::clamp(frameSeconds, 0.0f, 0.1f);
  accumulator += frameTime;
  while (accumulator >= fixedStep) {
    const float speed = input.sprint ? 9.0f : 4.5f;
    float x = (input.right ? 1.0f : 0.0f) - (input.left ? 1.0f : 0.0f);
    float z = (input.backward ? 1.0f : 0.0f) - (input.forward ? 1.0f : 0.0f);
    const float length = std::sqrt(x * x + z * z);
    if (length > 1.0f) { x /= length; z /= length; }

    const float worldX = x * std::cos(cameraYaw) + z * std::sin(cameraYaw);
    const float worldZ = -x * std::sin(cameraYaw) + z * std::cos(cameraYaw);
    if (cameraFallback) {
      scene.viewTarget[0] += worldX * speed * fixedStep;
      scene.viewTarget[2] += worldZ * speed * fixedStep;
    } else if (Node *player = scene.find(activeNode)) {
      const float radius = 0.38f;
      const float nextX = player->pos[0] + worldX * speed * fixedStep;
      const float nextZ = player->pos[2] + worldZ * speed * fixedStep;
      auto blocked = [&](float x, float z) {
        for (const Node &obstacle : scene.nodes) {
          if (obstacle.id == player->id || obstacle.type != "Box" ||
              obstacle.tags.find("solid") == std::string::npos) continue;
          const float halfX = std::fabs(obstacle.scale[0]) * 0.7f;
          const float halfZ = std::fabs(obstacle.scale[2]) * 0.7f;
          if (x + radius > obstacle.pos[0] - halfX && x - radius < obstacle.pos[0] + halfX &&
              z + radius > obstacle.pos[2] - halfZ && z - radius < obstacle.pos[2] + halfZ) return true;
        }
        return false;
      };
      // Resolve each axis separately: blocked motion stops on that axis while
      // the free axis continues, producing a stable wall slide at corners.
      if (!blocked(nextX, player->pos[2])) player->pos[0] = nextX;
      if (!blocked(player->pos[0], nextZ)) player->pos[2] = nextZ;
      if (input.jump && !jumpWasDown && player->pos[1] <= 0.001f)
        verticalVelocity = 7.0f;
      verticalVelocity -= 18.0f * fixedStep;
      player->pos[1] += verticalVelocity * fixedStep;
      if (player->pos[1] < 0.0f) {
        player->pos[1] = 0.0f;
        verticalVelocity = 0.0f;
      }
    }
    jumpWasDown = input.jump;
    accumulator -= fixedStep;
    elapsed += fixedStep;
  }
}
