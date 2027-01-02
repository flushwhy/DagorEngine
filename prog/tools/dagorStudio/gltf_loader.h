#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>

struct GltfMesh {
  std::vector<std::array<float, 3>> positions;
  std::vector<std::array<float, 3>> normals;
  std::vector<uint32_t> indices;
  std::array<float, 4> baseColor{1, 1, 1, 1};
  std::array<float, 3> boundsMin{0, 0, 0};
  std::array<float, 3> boundsMax{0, 0, 0};
};
struct GltfModel {
  std::vector<GltfMesh> meshes;
  size_t vertex_count() const;
  size_t triangle_count() const;
  std::array<float, 3> boundsMin{0, 0, 0};
  std::array<float, 3> boundsMax{0, 0, 0};
};
bool load_glb(const std::string &file, GltfModel &model, std::string *error = nullptr);
