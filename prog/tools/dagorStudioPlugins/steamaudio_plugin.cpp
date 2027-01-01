#include "plugin_registry.h"

#define MINIAUDIO_IMPLEMENTATION
#include <miniaudio.h>

#if defined(FLEEB_STEAMAUDIO_SDK_AVAILABLE)
#include <phonon.h>
#endif

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <limits>
#include <new>

namespace
{
constexpr const char *allocation_tag = "steamaudio";
constexpr ma_uint32 sample_rate = 48000;
constexpr ma_uint32 channel_count = 2;
constexpr ma_uint64 test_frame_count = 256;

struct alignas(std::max_align_t) AudioAllocation
{
  size_t size;
};

struct AudioPlugin
{
  FleebAllocApi alloc;
  ma_engine engine;
  ma_waveform tone;
  ma_data_source_node tone_node;
  bool initialized;
  bool tone_initialized;
  bool tone_node_initialized;
#if defined(FLEEB_STEAMAUDIO_SDK_AVAILABLE)
  IPLContext steam_context;
  IPLHRTF hrtf;
  IPLAudioSettings steam_audio_settings;
  bool steam_audio_initialized;
#endif
};

void *audio_malloc(size_t size, void *user_data)
{
  auto *alloc = static_cast<FleebAllocApi *>(user_data);
  if (!alloc || !alloc->alloc || size > std::numeric_limits<size_t>::max() - sizeof(AudioAllocation))
    return nullptr;

  const size_t total_size = sizeof(AudioAllocation) + size;
  void *memory = alloc->alloc(alloc->user_data, total_size, alignof(std::max_align_t), allocation_tag);
  if (!memory)
    return nullptr;

  auto *header = static_cast<AudioAllocation *>(memory);
  header->size = total_size;
  return header + 1;
}

void *audio_realloc(void *memory, size_t new_size, void *user_data)
{
  if (!memory)
    return audio_malloc(new_size, user_data);

  if (!new_size)
  {
    auto *header = static_cast<AudioAllocation *>(memory) - 1;
    auto *alloc = static_cast<FleebAllocApi *>(user_data);
    alloc->free(alloc->user_data, header, header->size, alignof(std::max_align_t), allocation_tag);
    return nullptr;
  }

  auto *header = static_cast<AudioAllocation *>(memory) - 1;
  const size_t old_size = header->size - sizeof(AudioAllocation);
  void *replacement = audio_malloc(new_size, user_data);
  if (!replacement)
    return nullptr;

  std::memcpy(replacement, memory, std::min(old_size, new_size));
  auto *alloc = static_cast<FleebAllocApi *>(user_data);
  alloc->free(alloc->user_data, header, header->size, alignof(std::max_align_t), allocation_tag);
  return replacement;
}

void audio_free(void *memory, void *user_data)
{
  if (!memory)
    return;

  auto *alloc = static_cast<FleebAllocApi *>(user_data);
  auto *header = static_cast<AudioAllocation *>(memory) - 1;
  alloc->free(alloc->user_data, header, header->size, alignof(std::max_align_t), allocation_tag);
}

#if defined(FLEEB_STEAMAUDIO_SDK_AVAILABLE)
void IPLCALL steam_audio_log(IPLLogLevel level, const char *message)
{
  std::fprintf(stderr, "[Fleeb Steam Audio %d] %s\n", static_cast<int>(level),
               message ? message : "");
}

bool initialize_steam_audio(AudioPlugin *plugin)
{
  IPLContextSettings context_settings = {};
  context_settings.version = STEAMAUDIO_VERSION;
  context_settings.logCallback = steam_audio_log;
  if (iplContextCreate(&context_settings, &plugin->steam_context) != IPL_STATUS_SUCCESS)
    return false;

  plugin->steam_audio_settings.samplingRate = sample_rate;
  plugin->steam_audio_settings.frameSize = static_cast<int>(test_frame_count);

  IPLHRTFSettings hrtf_settings = {};
  hrtf_settings.type = IPL_HRTFTYPE_DEFAULT;
  hrtf_settings.volume = 1.0f;
  hrtf_settings.normType = IPL_HRTFNORMTYPE_NONE;
  if (iplHRTFCreate(plugin->steam_context, &plugin->steam_audio_settings,
                    &hrtf_settings, &plugin->hrtf) != IPL_STATUS_SUCCESS) {
    iplContextRelease(&plugin->steam_context);
    return false;
  }

  plugin->steam_audio_initialized = true;
  return true;
}
#endif

void destroy_audio_plugin(void *instance, const FleebHostApi *host);

void *create_audio_plugin(const FleebHostApi *host)
{
  if (!host || host->abi_version != FLEEB_PLUGIN_ABI_VERSION ||
      !host->alloc.alloc || !host->alloc.realloc || !host->alloc.free)
    return nullptr;

  void *memory = host->alloc.alloc(host->alloc.user_data, sizeof(AudioPlugin),
                                   alignof(AudioPlugin), allocation_tag);
  if (!memory)
    return nullptr;

  auto *plugin = new (memory) AudioPlugin{host->alloc, {}, {}, {}, false, false, false
#if defined(FLEEB_STEAMAUDIO_SDK_AVAILABLE)
    , nullptr, nullptr, {}, false
#endif
  };
  ma_engine_config config = ma_engine_config_init();
  config.noDevice = MA_TRUE;
  config.channels = channel_count;
  config.sampleRate = sample_rate;
  config.allocationCallbacks.pUserData = &plugin->alloc;
  config.allocationCallbacks.onMalloc = audio_malloc;
  config.allocationCallbacks.onRealloc = audio_realloc;
  config.allocationCallbacks.onFree = audio_free;

  if (ma_engine_init(&config, &plugin->engine) != MA_SUCCESS)
  {
    plugin->~AudioPlugin();
    host->alloc.free(host->alloc.user_data, plugin, sizeof(AudioPlugin),
                     alignof(AudioPlugin), allocation_tag);
    return nullptr;
  }

  plugin->initialized = true;

  const ma_waveform_config tone_config = ma_waveform_config_init(
      ma_format_f32, channel_count, sample_rate, ma_waveform_type_sine, 0.25, 440.0);
  if (ma_waveform_init(&tone_config, &plugin->tone) != MA_SUCCESS) {
    destroy_audio_plugin(plugin, host);
    return nullptr;
  }
  plugin->tone_initialized = true;

  const ma_data_source_node_config node_config = ma_data_source_node_config_init(
      reinterpret_cast<ma_data_source *>(&plugin->tone));
  if (ma_data_source_node_init(ma_engine_get_node_graph(&plugin->engine), &node_config,
                               &plugin->engine.allocationCallbacks, &plugin->tone_node) != MA_SUCCESS) {
    destroy_audio_plugin(plugin, host);
    return nullptr;
  }
  plugin->tone_node_initialized = true;
  if (ma_node_attach_output_bus(reinterpret_cast<ma_node *>(&plugin->tone_node), 0,
                                ma_engine_get_endpoint(&plugin->engine), 0) != MA_SUCCESS) {
    destroy_audio_plugin(plugin, host);
    return nullptr;
  }

#if defined(FLEEB_STEAMAUDIO_SDK_AVAILABLE)
  if (!initialize_steam_audio(plugin) && host->log)
    host->log(host->log_user_data, 2, "Steam Audio initialization failed; miniaudio remains available.");
#endif
  return plugin;
}

void destroy_audio_plugin(void *instance, const FleebHostApi *)
{
  auto *plugin = static_cast<AudioPlugin *>(instance);
  if (!plugin)
    return;

#if defined(FLEEB_STEAMAUDIO_SDK_AVAILABLE)
  if (plugin->steam_audio_initialized) {
    if (plugin->hrtf)
      iplHRTFRelease(&plugin->hrtf);
    if (plugin->steam_context)
      iplContextRelease(&plugin->steam_context);
  }
#endif
  if (plugin->tone_node_initialized)
    ma_data_source_node_uninit(&plugin->tone_node, &plugin->engine.allocationCallbacks);
  if (plugin->tone_initialized)
    ma_waveform_uninit(&plugin->tone);
  if (plugin->initialized)
    ma_engine_uninit(&plugin->engine);

  FleebAllocApi alloc = plugin->alloc;
  plugin->~AudioPlugin();
  alloc.free(alloc.user_data, plugin, sizeof(AudioPlugin), alignof(AudioPlugin), allocation_tag);
}

const FleebPluginDesc description = {
    FLEEB_PLUGIN_ABI_VERSION, "steamaudio", FLEEB_PLUGIN_AUDIO,
    create_audio_plugin, destroy_audio_plugin};

bool render_headless_step(void *instance)
{
  auto *plugin = static_cast<AudioPlugin *>(instance);
  if (!plugin || !plugin->initialized)
    return false;

  std::array<float, test_frame_count * channel_count> output = {};
  ma_uint64 frames_read = 0;
  const ma_result result = ma_engine_read_pcm_frames(
      &plugin->engine, output.data(), test_frame_count, &frames_read);
  if (result != MA_SUCCESS || frames_read != test_frame_count) {
    std::fprintf(stderr, "[Fleeb Audio self-test] render result=%d frames=%llu\n",
                 static_cast<int>(result), static_cast<unsigned long long>(frames_read));
    return false;
  }

  const bool finite = std::all_of(output.begin(), output.end(), [](float sample) {
    return std::isfinite(sample);
  });
  const bool audible = std::any_of(output.begin(), output.end(), [](float sample) {
    return std::abs(sample) > 0.001f;
  });
  return finite && audible;
}
} // namespace

extern "C" const FleebPluginDesc *fleeb_steamaudio_plugin_entry(void)
{
  return &description;
}

int fleeb_steamaudio_plugin_self_test(int &checks, int &failed)
{
  auto check = [&](const char *name, bool passed) {
    ++checks;
    if (!passed) {
      ++failed;
      std::fprintf(stderr, "[Fleeb Audio self-test] failed: %s\n", name);
    }
  };

  const FleebHostApi host = make_default_fleeb_host_api();
  {
    PluginRegistry registry(host);
    check("plugin kind is audio", fleeb_steamaudio_plugin_entry()->kind == FLEEB_PLUGIN_AUDIO);
    check("static registration", registry.register_static(fleeb_steamaudio_plugin_entry()));

    void *instance = registry.create("steamaudio");
    check("headless engine initializes", instance != nullptr);
    if (instance)
    {
      check("headless mixer renders frames", render_headless_step(instance));
      check("registry shutdown succeeds", registry.destroy("steamaudio", instance));
    }
  }

  check("live bytes return to zero", fleeb_tag_live_bytes(allocation_tag) == 0);
  check("allocation count returns to zero", fleeb_tag_allocation_count(allocation_tag) == 0);
  check("allocation tag has no leaks", fleeb_tag_has_no_leaks(allocation_tag));
  return failed == 0 ? 0 : 1;
}
