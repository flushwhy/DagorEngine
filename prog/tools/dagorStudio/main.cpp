// Dagor Studio - lightweight standalone editor shell (Phase 1).
#include "editor_app.h"

#include <cstdio>
#include <cstring>

int main(int argc, char **argv)
{
  EditorApp app;
  const char *sceneFile = nullptr;

  for (int i = 1; i < argc; ++i) {
    if (!std::strcmp(argv[i], "--self-test")) return editor_self_test();
    if (!std::strcmp(argv[i], "--smoke-test")) app.smokeTest = true;
    if (!std::strcmp(argv[i], "--scene") && i + 1 < argc) sceneFile = argv[++i];
    if (!std::strcmp(argv[i], "--project") && i + 1 < argc) {
      app.projectDir = argv[++i];
      app.fsDir = app.projectDir;
      std::snprintf(app.projectPath, sizeof(app.projectPath), "%s", app.projectDir.c_str());
      char scene[sizeof(app.scenePath)];
      std::snprintf(scene, sizeof(scene), "%s/scene.json", app.projectDir.c_str());
      std::snprintf(app.scenePath, sizeof(app.scenePath), "%s", scene);
    }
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
