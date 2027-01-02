#pragma once
#include "datablock_parser.h"
#include <array>
#include <string>
#include <utility>
#include <vector>

struct Keyframe {
  float time = 0;
  std::array<float, 3> value{};
};

struct Notify {
  float time = 0;
  std::string name;
};

struct LightSettings {
  std::string type = "Point";
  std::array<float, 3> color{1.0f, 0.88f, 0.68f};
  float intensity = 2.0f;
  float range = 10.0f;
  float spotAngle = 45.0f;
};

struct Node {
  int id = 0;
  std::string name = "Node";
  std::string type = "Node";
  int parent = 0;
  bool visible = true;
  float pos[3] = {0, 0, 0};
  float rot[3] = {0, 0, 0};
  float scale[3] = {1, 1, 1};
  std::string tags;
  std::string assetPath;
  std::string material = "default";
  std::array<float, 4> color{1, 1, 1, 1};
  bool useColor = false;
  LightSettings light;
  std::vector<std::pair<std::string, std::string>> props;
  std::array<std::vector<Keyframe>, 3> keys;
};

struct Environment {
  float sunElevation = 45.0f;
  float sunAzimuth = 35.0f;
  std::array<float, 3> sunColor{1.0f, 0.92f, 0.78f};
  float sunIntensity = 1.0f;
  std::array<float, 3> ambientColor{0.48f, 0.59f, 0.76f};
  std::array<float, 3> groundColor{0.30f, 0.31f, 0.34f};
  float ambientIntensity = 0.58f;
  std::array<float, 3> skyTop{0.14f, 0.25f, 0.38f};
  std::array<float, 3> skyHorizon{0.48f, 0.58f, 0.64f};
  bool fogEnabled = true;
  std::array<float, 3> fogColor{0.55f, 0.62f, 0.66f};
  float fogStart = 22.0f;
  float fogEnd = 64.0f;
  float exposure = 1.0f;
  std::string tonemap = "ACES";
};

struct SceneState {
  Environment environment;
  std::vector<Node> nodes;
  std::vector<float> height, layer;
  std::vector<Notify> events;
  float duration = 2.0f;
  int fps = 30;
  bool topDown = false;
  std::array<float, 3> viewTarget{0, 0, 0};
  float viewDistance = 24;
  int shadingMode = 3;
  int matcapPreset = 0;
};

struct SceneDoc : SceneState {
  std::string path;
  std::vector<SceneState> undoStack, redoStack;
  int nextId = 2;

  void reset();
  int add_node(const std::string &name, const std::string &type, int parent = 1);
  bool remove_node(int id);
  bool set_parent(int id, int parent);
  Node *find(int id);
  const Node *find(int id) const;
  int index_of(int id) const;
  void snapshot();
  bool undo_change();
  bool redo_change();
  std::string to_json() const;
  bool save_json(const std::string &file, std::string *err = nullptr);
  bool load_json(const std::string &file, std::string *err = nullptr);
  bool import_blk(const std::string &file, std::string *err = nullptr);
  bool parse_blk(const std::string &file, DataBlockDocument &document, std::string *err = nullptr) const;
};
