#pragma once

#include <plugin/fleeb_plugin.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

class PluginRegistry {
public:
  explicit PluginRegistry(const FleebHostApi &host);
  ~PluginRegistry();

  PluginRegistry(const PluginRegistry &) = delete;
  PluginRegistry &operator=(const PluginRegistry &) = delete;

  bool register_static(const FleebPluginDesc *description);
  bool load_dynamic(const char *path);
  void *create(const char *name);
  // Use the plugin name as its allocation tag for automatic leak checks.
  bool destroy(const char *name, void *instance);

private:
  struct Entry {
    const FleebPluginDesc *description = nullptr;
    void *library = nullptr;
    std::vector<void *> instances;
  };

  const FleebHostApi &host;
  std::vector<Entry> entries;
};

FleebHostApi make_default_fleeb_host_api();
uint64_t fleeb_tag_live_bytes(const char *tag);
uint64_t fleeb_tag_allocation_count(const char *tag);
bool fleeb_tag_has_no_leaks(const char *tag);
int fleeb_plugin_registry_self_test(int &checks, int &failed);
