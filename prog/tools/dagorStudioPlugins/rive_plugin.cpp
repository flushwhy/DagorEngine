#include "plugin_registry.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <new>

#if defined(FLEEB_RIVE_CPP_AVAILABLE)
#include <rive/file.hpp>
#endif

namespace
{
constexpr const char *allocation_tag = "rive";
constexpr std::uint32_t overlay_width = 64;
constexpr std::uint32_t overlay_height = 64;
constexpr std::size_t pixel_bytes =
    static_cast<std::size_t>(overlay_width) * overlay_height * 4;

struct RivePlugin
{
  FleebAllocApi alloc;
  std::uint8_t *pixels;
  std::size_t size;
  std::uint64_t frame_index;
  double elapsed_seconds;
  bool initialized;
#if defined(FLEEB_RIVE_CPP_AVAILABLE)
  // Keep runtime objects private to this C++ implementation.
  rive::File *active_file;
#endif
};

void clear_overlay(RivePlugin *plugin)
{
  if (plugin && plugin->pixels)
    std::memset(plugin->pixels, 0, plugin->size);
}

void render_overlay(RivePlugin *plugin, double delta_seconds)
{
  if (!plugin || !plugin->initialized || !plugin->pixels)
    return;

  const double safe_delta = std::clamp(delta_seconds, 0.0, 0.1);
  plugin->elapsed_seconds += safe_delta;
  ++plugin->frame_index;

  clear_overlay(plugin);

  const double pulse = 0.5 + 0.5 * std::sin(plugin->elapsed_seconds * 2.0);
  const std::uint8_t pulse_channel =
      static_cast<std::uint8_t>(96.0 + pulse * 96.0);

  for (std::uint32_t y = 0; y < overlay_height; ++y)
  {
    for (std::uint32_t x = 0; x < overlay_width; ++x)
    {
      const bool border = x < 3 || y < 3 ||
                          x >= overlay_width - 3 || y >= overlay_height - 3;
      const bool mark = (x >= 12 && x < 52 && y >= 28 && y < 36) ||
                        (y >= 12 && y < 52 && x >= 28 && x < 36);
      if (!border && !mark)
        continue;

      const std::size_t offset =
          (static_cast<std::size_t>(y) * overlay_width + x) * 4;
      plugin->pixels[offset + 0] = border ? 49 : pulse_channel;
      plugin->pixels[offset + 1] = border ? pulse_channel : 184;
      plugin->pixels[offset + 2] = border ? 120 : 72;
      plugin->pixels[offset + 3] = 220;
    }
  }
}

void *create_plugin(const FleebHostApi *host)
{
  if (!host || host->abi_version != FLEEB_PLUGIN_ABI_VERSION ||
      !host->alloc.alloc || !host->alloc.free)
    return nullptr;

  void *memory = host->alloc.alloc(host->alloc.user_data, sizeof(RivePlugin),
                                   alignof(RivePlugin), allocation_tag);
  if (!memory)
    return nullptr;

  auto *plugin = new (memory) RivePlugin{
      host->alloc, nullptr, pixel_bytes, 0, 0.0, false
#if defined(FLEEB_RIVE_CPP_AVAILABLE)
      , nullptr
#endif
  };

  plugin->pixels = static_cast<std::uint8_t *>(
      plugin->alloc.alloc(plugin->alloc.user_data, plugin->size,
                          alignof(std::uint32_t), allocation_tag));
  if (!plugin->pixels)
  {
    FleebAllocApi alloc = plugin->alloc;
    plugin->~RivePlugin();
    alloc.free(alloc.user_data, plugin, sizeof(RivePlugin),
               alignof(RivePlugin), allocation_tag);
    return nullptr;
  }

  plugin->initialized = true;
  clear_overlay(plugin);

#if defined(FLEEB_RIVE_CPP_AVAILABLE)
  if (host->log)
    host->log(host->log_user_data, 1,
              "Rive C++ runtime headers are available; using the software overlay until an asset is loaded.");
#endif
  return plugin;
}

void destroy_plugin(void *instance, const FleebHostApi *)
{
  auto *plugin = static_cast<RivePlugin *>(instance);
  if (!plugin)
    return;

  if (plugin->pixels)
    plugin->alloc.free(plugin->alloc.user_data, plugin->pixels,
                       plugin->size, alignof(std::uint32_t), allocation_tag);

  FleebAllocApi alloc = plugin->alloc;
  plugin->~RivePlugin();
  alloc.free(alloc.user_data, plugin, sizeof(RivePlugin),
             alignof(RivePlugin), allocation_tag);
}

const FleebPluginDesc description = {
    FLEEB_PLUGIN_ABI_VERSION, "rive", FLEEB_PLUGIN_UI,
    create_plugin, destroy_plugin};

bool overlay_has_pixels(const RivePlugin *plugin)
{
  if (!plugin || !plugin->pixels)
    return false;

  for (std::size_t i = 3; i < plugin->size; i += 4)
  {
    if (plugin->pixels[i] != 0)
      return true;
  }
  return false;
}
} // namespace

extern "C" const FleebPluginDesc *fleeb_rive_plugin_entry(void)
{
  return &description;
}

int fleeb_rive_plugin_self_test(int &checks, int &failed)
{
  auto check = [&](const char *name, bool passed) {
    ++checks;
    if (!passed)
    {
      ++failed;
      std::fprintf(stderr, "[Fleeb Rive self-test] failed: %s\n", name);
    }
  };

  const FleebHostApi host = make_default_fleeb_host_api();
  {
    PluginRegistry registry(host);
    check("plugin kind is UI", fleeb_rive_plugin_entry()->kind == FLEEB_PLUGIN_UI);
    check("static registration", registry.register_static(fleeb_rive_plugin_entry()));

    void *instance = registry.create("rive");
    check("offscreen overlay initializes", instance != nullptr);
    if (instance)
    {
      auto *plugin = static_cast<RivePlugin *>(instance);
      check("overlay buffer is 64 by 64 RGBA",
            plugin->size == pixel_bytes && plugin->pixels != nullptr);

      render_overlay(plugin, 1.0 / 60.0);
      check("overlay frame contains pixel data", overlay_has_pixels(plugin));
      check("animation timer advances",
            plugin->frame_index == 1 && plugin->elapsed_seconds > 0.0);

      render_overlay(plugin, 1.0 / 60.0);
      check("overlay can step more than one frame",
            plugin->frame_index == 2 && overlay_has_pixels(plugin));
      check("registry shutdown succeeds", registry.destroy("rive", instance));
    }
  }

  check("live bytes return to zero", fleeb_tag_live_bytes(allocation_tag) == 0);
  check("allocation count returns to zero",
        fleeb_tag_allocation_count(allocation_tag) == 0);
  check("allocation tag has no leaks", fleeb_tag_has_no_leaks(allocation_tag));
  return failed == 0 ? 0 : 1;
}
