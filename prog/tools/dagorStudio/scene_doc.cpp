#include "scene_doc.h"
#include <netImgui/nlohmann_json/json.hpp>
#include <algorithm>
#include <fstream>
#include <sstream>

using json = nlohmann::json;
static constexpr int terrainCells = 64 * 64;

void SceneDoc::reset()
{
  static_cast<SceneState &>(*this) = SceneState{};
  height.assign(terrainCells, 0.5f);
  layer.assign(terrainCells, 0.0f);
  Node root;
  root.id = 1;
  root.name = "Root";
  nodes.push_back(root);
  nextId = 2;
  undoStack.clear();
  redoStack.clear();
}

int SceneDoc::add_node(const std::string &name, const std::string &type, int parent)
{
  Node n;
  n.id = nextId++;
  n.name = name.empty() ? "Node" : name;
  n.type = type.empty() ? "Node" : type;
  n.parent = find(parent) ? parent : 1;
  nodes.push_back(n);
  return n.id;
}

bool SceneDoc::remove_node(int id)
{
  int i = index_of(id);
  if (id == 1 || i < 0) return false;
  int parent = nodes[i].parent;
  for (Node &n : nodes) if (n.parent == id) n.parent = parent;
  nodes.erase(nodes.begin() + i);
  return true;
}

bool SceneDoc::set_parent(int id, int parent)
{
  if (id == 1 || !find(id) || !find(parent)) return false;
  for (int p = parent; p != 0; p = find(p) ? find(p)->parent : 0)
    if (p == id) return false;
  find(id)->parent = parent;
  return true;
}

int SceneDoc::index_of(int id) const
{
  for (int i = 0; i < (int)nodes.size(); ++i) if (nodes[i].id == id) return i;
  return -1;
}
Node *SceneDoc::find(int id) { int i = index_of(id); return i < 0 ? nullptr : &nodes[i]; }
const Node *SceneDoc::find(int id) const { int i = index_of(id); return i < 0 ? nullptr : &nodes[i]; }

void SceneDoc::snapshot()
{
  undoStack.push_back(*this);
  if (undoStack.size() > 100) undoStack.erase(undoStack.begin());
  redoStack.clear();
}
bool SceneDoc::undo_change()
{
  if (undoStack.empty()) return false;
  redoStack.push_back(*this);
  static_cast<SceneState &>(*this) = std::move(undoStack.back());
  undoStack.pop_back();
  return true;
}
bool SceneDoc::redo_change()
{
  if (redoStack.empty()) return false;
  undoStack.push_back(*this);
  static_cast<SceneState &>(*this) = std::move(redoStack.back());
  redoStack.pop_back();
  return true;
}

std::string SceneDoc::to_json() const
{
  const Environment &e = environment;
  json environmentJson = {
    {"sun", {{"elevation", e.sunElevation}, {"azimuth", e.sunAzimuth},
              {"color", e.sunColor}, {"intensity", e.sunIntensity}}},
    {"ambient", {{"sky_color", e.ambientColor}, {"ground_color", e.groundColor},
                  {"intensity", e.ambientIntensity}}},
    {"sky", {{"top", e.skyTop}, {"horizon", e.skyHorizon}}},
    {"fog", {{"enabled", e.fogEnabled}, {"color", e.fogColor},
              {"start", e.fogStart}, {"end", e.fogEnd}}},
    {"exposure", e.exposure}, {"tonemap", e.tonemap}
  };
  json j = {{"version", 2}, {"next_id", nextId}, {"nodes", json::array()},
            {"environment", environmentJson},
            {"duration", duration}, {"fps", fps}, {"events", json::array()},
            {"editor_view", {{"top_down", topDown}, {"target", viewTarget}, {"distance", viewDistance}}}};
  for (const Node &n : nodes) {
    json o = {{"id", n.id}, {"name", n.name}, {"type", n.type}, {"parent", n.parent},
              {"visible", n.visible}, {"pos", n.pos}, {"rot", n.rot}, {"scale", n.scale},
              {"tags", n.tags}, {"props", n.props}, {"keys", json::array()},
              {"material", n.material}, {"color", n.color}, {"use_color", n.useColor}};
    if (n.type == "Light")
      o["light"] = {{"type", n.light.type}, {"color", n.light.color},
                    {"intensity", n.light.intensity}, {"range", n.light.range},
                    {"spot_angle", n.light.spotAngle}};
    for (const auto &track : n.keys) {
      json k = json::array();
      for (const auto &key : track) k.push_back({{"time", key.time}, {"value", key.value}});
      o["keys"].push_back(k);
    }
    j["nodes"].push_back(o);
  }
  for (const auto &e : events) j["events"].push_back({{"time", e.time}, {"name", e.name}});
  return j.dump(2) + "\n";
}

bool SceneDoc::save_json(const std::string &file, std::string *err)
{
  std::ofstream terrain(file + ".height.json", std::ios::binary);
  if (!terrain || !(terrain << json{{"height", height}, {"layer", layer}}.dump())) {
    if (err) *err = "cannot write heightmap";
    return false;
  }
  terrain.close();
  std::ofstream out(file, std::ios::binary);
  if (!out || !(out << to_json())) {
    if (err) *err = "cannot write " + file;
    return false;
  }
  path = file;
  return true;
}

bool SceneDoc::load_json(const std::string &file, std::string *err)
{
  try {
    std::ifstream in(file, std::ios::binary);
    if (!in) throw std::runtime_error("cannot open " + file);
    json j; in >> j;
    SceneState state;
    state.height.assign(terrainCells, 0.5f);
    state.layer.assign(terrainCells, 0.0f);
    state.duration = std::max(0.01f, j.value("duration", 2.0f));
    state.fps = std::clamp(j.value("fps", 30), 1, 120);
    if (j.contains("editor_view")) {
      const auto &view = j.at("editor_view");
      state.topDown = view.value("top_down", false);
      if (view.contains("target")) state.viewTarget = view.at("target").get<std::array<float, 3>>();
      state.viewDistance = std::clamp(view.value("distance", 24.0f), 4.0f, 120.0f);
    }
    if (j.contains("environment")) {
      const auto &env = j.at("environment");
      auto read_color = [](const json &source, const char *key, std::array<float, 3> &value) {
        if (source.contains(key)) value = source.at(key).get<std::array<float, 3>>();
      };
      if (env.contains("sun")) {
        const auto &sun = env.at("sun");
        state.environment.sunElevation = sun.value("elevation", state.environment.sunElevation);
        state.environment.sunAzimuth = sun.value("azimuth", state.environment.sunAzimuth);
        read_color(sun, "color", state.environment.sunColor);
        state.environment.sunIntensity = std::max(0.0f, sun.value("intensity", state.environment.sunIntensity));
      }
      if (env.contains("ambient")) {
        const auto &ambient = env.at("ambient");
        read_color(ambient, "sky_color", state.environment.ambientColor);
        read_color(ambient, "ground_color", state.environment.groundColor);
        state.environment.ambientIntensity = std::max(0.0f, ambient.value("intensity", state.environment.ambientIntensity));
      }
      if (env.contains("sky")) {
        read_color(env.at("sky"), "top", state.environment.skyTop);
        read_color(env.at("sky"), "horizon", state.environment.skyHorizon);
      }
      if (env.contains("fog")) {
        const auto &fog = env.at("fog");
        state.environment.fogEnabled = fog.value("enabled", state.environment.fogEnabled);
        read_color(fog, "color", state.environment.fogColor);
        state.environment.fogStart = std::max(0.0f, fog.value("start", state.environment.fogStart));
        state.environment.fogEnd = std::max(state.environment.fogStart + 0.01f, fog.value("end", state.environment.fogEnd));
      }
      state.environment.exposure = std::max(0.0f, env.value("exposure", state.environment.exposure));
      state.environment.tonemap = env.value("tonemap", state.environment.tonemap);
      if (state.environment.tonemap != "None" && state.environment.tonemap != "ACES" && state.environment.tonemap != "Reinhard")
        state.environment.tonemap = "ACES";
    }
    int next = 2;
    for (const auto &o : j.at("nodes")) {
      Node n;
      n.id = o.at("id").get<int>();
      n.name = o.value("name", std::string("Node"));
      n.type = o.value("type", std::string("Node"));
      n.parent = o.value("parent", 0);
      n.visible = o.value("visible", true);
      auto read_vec = [&](const char *key, float *v) {
        if (o.contains(key)) {
          auto a = o.at(key).get<std::array<float, 3>>();
          std::copy(a.begin(), a.end(), v);
        }
      };
      read_vec("pos", n.pos); read_vec("rot", n.rot); read_vec("scale", n.scale);
      n.tags = o.value("tags", std::string());
      if (o.contains("props")) n.props = o.at("props").get<decltype(n.props)>();
      for (const auto &p : n.props) if (p.first == "material") n.material = p.second;
      n.material = o.value("material", n.material);
      if (o.contains("color")) n.color = o.at("color").get<std::array<float, 4>>();
      n.useColor = o.value("use_color", o.contains("color"));
      if (n.type == "Light" && o.contains("light")) {
        const auto &light = o.at("light");
        n.light.type = light.value("type", std::string("Point"));
        if (n.light.type != "Directional" && n.light.type != "Point" && n.light.type != "Spot")
          n.light.type = "Point";
        if (light.contains("color")) n.light.color = light.at("color").get<std::array<float, 3>>();
        n.light.intensity = std::max(0.0f, light.value("intensity", n.light.intensity));
        n.light.range = std::max(0.01f, light.value("range", n.light.range));
        n.light.spotAngle = std::clamp(light.value("spot_angle", n.light.spotAngle), 1.0f, 89.0f);
      }
      if (o.contains("keys")) {
        const auto &tracks = o.at("keys");
        for (size_t t = 0; t < std::min(tracks.size(), n.keys.size()); ++t)
          for (const auto &k : tracks.at(t))
            n.keys[t].push_back({k.at("time").get<float>(), k.at("value").get<std::array<float, 3>>()});
      }
      next = std::max(next, n.id + 1);
      state.nodes.push_back(n);
    }
    if (state.nodes.empty()) throw std::runtime_error("no nodes");
    if (j.contains("events"))
      for (const auto &e : j.at("events"))
        state.events.push_back({e.at("time").get<float>(), e.at("name").get<std::string>()});
    std::ifstream terrain(file + ".height.json", std::ios::binary);
    if (terrain) {
      json t; terrain >> t;
      auto h = t.at("height").get<std::vector<float>>();
      auto l = t.at("layer").get<std::vector<float>>();
      if (h.size() != terrainCells || l.size() != terrainCells) throw std::runtime_error("invalid heightmap dimensions");
      state.height = std::move(h); state.layer = std::move(l);
    }
    static_cast<SceneState &>(*this) = std::move(state);
    nextId = next; path = file;
    undoStack.clear(); redoStack.clear();
    return true;
  } catch (const std::exception &e) {
    if (err) *err = e.what();
    return false;
  }
}

bool SceneDoc::import_blk(const std::string &file, std::string *err)
{
  std::ifstream in(file);
  if (!in) { if (err) *err = "cannot open " + file; return false; }
  std::string line;
  int count = 0;
  while (std::getline(in, line)) {
    auto p = line.find("name");
    if (p == std::string::npos) continue;
    auto a = line.find('"', p), b = a == std::string::npos ? a : line.find('"', a + 1);
    if (b == std::string::npos) continue;
    if (!count) snapshot();
    add_node(line.substr(a + 1, b - a - 1), "Node");
    ++count;
  }
  if (!count && err) *err = "no named objects in " + file;
  return count != 0;
}
