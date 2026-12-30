#pragma once
#include <array>
#include <string>

struct StudioMaterial {
  const char *name;
  std::array<float, 4> rgba;
};

inline constexpr StudioMaterial studioMaterials[] = {
  {"default", {0.41f, 0.69f, 0.66f, 1}},
  {"stone", {0.57f, 0.48f, 0.37f, 1}},
  {"cobble", {0.27f, 0.32f, 0.36f, 1}},
  {"courtyard_stone", {0.23f, 0.28f, 0.32f, 1}},
  {"floor", {0.30f, 0.33f, 0.35f, 1}},
  {"stone_tile", {0.35f, 0.38f, 0.40f, 1}},
  {"wood", {0.35f, 0.22f, 0.13f, 1}},
  {"crate", {0.48f, 0.32f, 0.18f, 1}},
  {"brass", {0.76f, 0.55f, 0.23f, 1}},
  {"iron", {0.24f, 0.28f, 0.31f, 1}},
  {"water", {0.05f, 0.25f, 0.32f, 1}},
  {"accent", {0.25f, 0.83f, 0.91f, 1}},
  {"roof", {0.32f, 0.27f, 0.23f, 1}},
  {"warm_light", {1.0f, 0.69f, 0.27f, 1}},
  {"cool_light", {0.47f, 0.66f, 1.0f, 1}}
};

inline const StudioMaterial &studio_material(const std::string &name)
{
  for (const auto &m : studioMaterials) if (name == m.name) return m;
  return studioMaterials[0];
}
