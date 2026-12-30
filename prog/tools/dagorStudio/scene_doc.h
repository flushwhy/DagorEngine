#pragma once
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
  std::string material = "default";
  std::array<float, 4> color{1, 1, 1, 1};
  bool useColor = false;
  std::vector<std::pair<std::string, std::string>> props;
  std::array<std::vector<Keyframe>, 3> keys;
};

struct SceneState {
  std::vector<Node> nodes;
  std::vector<float> height, layer;
  std::vector<Notify> events;
  float duration = 2.0f;
  int fps = 30;
  bool topDown = false;
  std::array<float, 3> viewTarget{0, 0, 0};
  float viewDistance = 24;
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
};
