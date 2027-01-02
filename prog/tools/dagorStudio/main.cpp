// Fleeb Studio - lightweight standalone editor shell.
#include "editor_app.h"
#include "city_walk_test.h"

#include <cstdio>
#include <cstring>

int main(int argc, char **argv)
{
  EditorApp app;
  const char *sceneFile = nullptr;
  const char *cityOutput = nullptr;

  for (int i = 1; i < argc; ++i) {
    if (!std::strcmp(argv[i], "--self-test")) return editor_self_test();
    if (!std::strcmp(argv[i], "--smoke-test")) app.smokeTest = true;
    if (!std::strcmp(argv[i], "--scene") && i + 1 < argc) sceneFile = argv[++i];
    if (!std::strcmp(argv[i], "--create-city-walk-scene") && i + 1 < argc) cityOutput = argv[++i];
    if (!std::strcmp(argv[i], "--project") && i + 1 < argc) {
      app.projectDir = argv[++i];
      app.fsDir = app.projectDir;
      char scene[sizeof(app.scenePath)];
      std::snprintf(scene, sizeof(scene), "%s/scene.json", app.projectDir.c_str());
      std::snprintf(app.scenePath, sizeof(app.scenePath), "%s", scene);
    }
  }

  if (cityOutput) {
    SceneDoc city = CityWalk::make_scene();
    std::string error;
    if (!city.save_json(cityOutput, &error)) { std::fprintf(stderr, "City Walk scene: %s\n", error.c_str()); return 1; }
    return 0;
  }
  if (sceneFile) {
    app.open_scene(sceneFile);
    if (app.doc.path != sceneFile) {
      if (!app.logs.empty()) std::fprintf(stderr, "%s\n", app.logs.back().c_str());
      return 1;
    }
  }
  return run_editor(app, argc, argv);
}
