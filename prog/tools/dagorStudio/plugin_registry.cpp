#include "plugin_registry.h"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#if defined(_WIN32)
#include <malloc.h>
#endif

#if defined(FLEEB_PLUGIN_DYNAMIC_LOADING)
#include <osApiWrappers/dag_dynLib.h>
#endif

namespace {
constexpr size_t tag_slot_count = 32;
constexpr size_t tag_name_size = 64;

struct TagStats {
  char name[tag_name_size] = {};
  std::atomic<bool> ready{false};
  std::atomic<uint64_t> live_bytes{0};
  std::atomic<uint64_t> allocation_count{0};
};

TagStats tag_stats[tag_slot_count];
std::mutex tag_stats_mutex;

TagStats *find_tag(const char *tag, bool create)
{
  const char *name = tag ? tag : "untagged";
  if (std::strlen(name) >= tag_name_size)
    return nullptr;

  for (TagStats &stats : tag_stats) {
    if (stats.ready.load(std::memory_order_acquire) &&
        std::strcmp(stats.name, name) == 0)
      return &stats;
  }

  if (!create)
    return nullptr;

  std::lock_guard<std::mutex> lock(tag_stats_mutex);
  for (TagStats &stats : tag_stats) {
    if (stats.ready.load(std::memory_order_acquire) &&
        std::strcmp(stats.name, name) == 0)
      return &stats;
  }

  for (TagStats &stats : tag_stats) {
    if (!stats.ready.load(std::memory_order_relaxed)) {
      std::strncpy(stats.name, name, tag_name_size - 1);
      stats.name[tag_name_size - 1] = '\0';
      stats.ready.store(true, std::memory_order_release);
      return &stats;
    }
  }

  return nullptr;
}

void *aligned_allocate(size_t size, size_t alignment)
{
  alignment = std::max(alignment, alignof(void *));
  if ((alignment & (alignment - 1)) != 0)
    return nullptr;
#if defined(_WIN32)
  return _aligned_malloc(size ? size : 1, alignment);
#else
  void *memory = nullptr;
  if (posix_memalign(&memory, alignment, size ? size : 1) != 0)
    return nullptr;
  return memory;
#endif
}

void aligned_free(void *memory)
{
#if defined(_WIN32)
  _aligned_free(memory);
#else
  std::free(memory);
#endif
}

void *host_alloc(void *, size_t size, size_t alignment, const char *tag)
{
  if (!size)
    return nullptr;

  void *memory = aligned_allocate(size, alignment);
  if (!memory)
    return nullptr;

  TagStats *stats = find_tag(tag, true);
  if (!stats) {
    aligned_free(memory);
    return nullptr;
  }

  stats->live_bytes.fetch_add(size, std::memory_order_relaxed);
  stats->allocation_count.fetch_add(1, std::memory_order_relaxed);
  return memory;
}

void *host_realloc(void *, void *memory, size_t old_size, size_t new_size,
                   size_t alignment, const char *tag)
{
  if (!memory)
    return host_alloc(nullptr, new_size, alignment, tag);

  TagStats *stats = find_tag(tag, false);
  if (!stats)
    return nullptr;

  if (!new_size) {
    stats->live_bytes.fetch_sub(old_size, std::memory_order_relaxed);
    stats->allocation_count.fetch_sub(1, std::memory_order_relaxed);
    aligned_free(memory);
    return nullptr;
  }

  void *replacement = aligned_allocate(new_size, alignment);
  if (!replacement)
    return nullptr;

  std::memcpy(replacement, memory, std::min(old_size, new_size));
  aligned_free(memory);
  stats->live_bytes.fetch_add(new_size, std::memory_order_relaxed);
  stats->live_bytes.fetch_sub(old_size, std::memory_order_relaxed);
  return replacement;
}

void host_free(void *, void *memory, size_t size, size_t, const char *tag)
{
  if (!memory)
    return;

  if (TagStats *stats = find_tag(tag, false)) {
    stats->live_bytes.fetch_sub(size, std::memory_order_relaxed);
    stats->allocation_count.fetch_sub(1, std::memory_order_relaxed);
  }

  aligned_free(memory);
}

void host_log(void *, int level, const char *message)
{
  std::fprintf(stderr, "[Fleeb plugin %d] %s\n", level, message ? message : "");
}

const FleebHostApi &test_host()
{
  static FleebHostApi host = make_default_fleeb_host_api();
  return host;
}

int test_create_count = 0;
int test_destroy_count = 0;

void *test_create(const FleebHostApi *)
{
  ++test_create_count;
  return &test_create_count;
}

void test_destroy(void *, const FleebHostApi *)
{
  ++test_destroy_count;
}

} // namespace

FleebHostApi make_default_fleeb_host_api()
{
  FleebHostApi host = {};
  host.abi_version = FLEEB_PLUGIN_ABI_VERSION;
  host.alloc.alloc = host_alloc;
  host.alloc.realloc = host_realloc;
  host.alloc.free = host_free;
  host.log = host_log;
  return host;
}

uint64_t fleeb_tag_live_bytes(const char *tag)
{
  TagStats *stats = find_tag(tag, false);
  return stats ? stats->live_bytes.load(std::memory_order_relaxed) : 0;
}

uint64_t fleeb_tag_allocation_count(const char *tag)
{
  TagStats *stats = find_tag(tag, false);
  return stats ? stats->allocation_count.load(std::memory_order_relaxed) : 0;
}

bool fleeb_tag_has_no_leaks(const char *tag)
{
  const uint64_t bytes = fleeb_tag_live_bytes(tag);
  const uint64_t allocations = fleeb_tag_allocation_count(tag);
  if (bytes || allocations) {
    std::fprintf(stderr, "Fleeb plugin allocation leak: %s has %llu bytes in %llu allocations\n",
                 tag ? tag : "untagged", static_cast<unsigned long long>(bytes),
                 static_cast<unsigned long long>(allocations));
  }
  return bytes == 0 && allocations == 0;
}

PluginRegistry::PluginRegistry(const FleebHostApi &host_api) : host(host_api) {}

PluginRegistry::~PluginRegistry()
{
  for (Entry &entry : entries) {
    for (void *instance : entry.instances)
      entry.description->destroy(instance, &host);

    fleeb_tag_has_no_leaks(entry.description->name);

#if defined(FLEEB_PLUGIN_DYNAMIC_LOADING)
    if (entry.library)
      os_dll_close(entry.library);
#endif
  }
}

bool PluginRegistry::register_static(const FleebPluginDesc *description)
{
  if (!description || description->abi_version != FLEEB_PLUGIN_ABI_VERSION ||
      !description->name || !description->create || !description->destroy)
    return false;

  for (const Entry &entry : entries) {
    if (std::strcmp(entry.description->name, description->name) == 0)
      return false;
  }

  entries.push_back({description, nullptr, {}});
  return true;
}

bool PluginRegistry::load_dynamic(const char *path)
{
#if defined(FLEEB_PLUGIN_DYNAMIC_LOADING)
  if (!path)
    return false;

  void *library = os_dll_load(path);
  if (!library)
    return false;

  auto entry_point = reinterpret_cast<fleeb_plugin_entry_fn>(
      os_dll_get_symbol(library, "fleeb_plugin_entry"));
  const FleebPluginDesc *description = entry_point ? entry_point() : nullptr;
  if (!register_static(description)) {
    os_dll_close(library);
    return false;
  }

  entries.back().library = library;
  return true;
#else
  (void)path;
  return false;
#endif
}

void *PluginRegistry::create(const char *name)
{
  if (!name)
    return nullptr;

  for (Entry &entry : entries) {
    if (std::strcmp(entry.description->name, name) == 0) {
      void *instance = entry.description->create(&host);
      if (instance)
        entry.instances.push_back(instance);
      return instance;
    }
  }

  return nullptr;
}

bool PluginRegistry::destroy(const char *name, void *instance)
{
  if (!name || !instance)
    return false;

  for (Entry &entry : entries) {
    if (std::strcmp(entry.description->name, name) == 0) {
      auto found = std::find(entry.instances.begin(), entry.instances.end(), instance);
      if (found == entry.instances.end())
        return false;

      entry.description->destroy(instance, &host);
      entry.instances.erase(found);
      return fleeb_tag_has_no_leaks(entry.description->name);
    }
  }

  return false;
}

int fleeb_plugin_registry_self_test(int &checks, int &failed)
{
  auto check = [&](bool passed) {
    ++checks;
    if (!passed)
      ++failed;
  };

  static const FleebPluginDesc valid_description = {
      FLEEB_PLUGIN_ABI_VERSION, "self-test-plugin", FLEEB_PLUGIN_AUDIO,
      test_create, test_destroy};
  static const FleebPluginDesc invalid_description = {
      FLEEB_PLUGIN_ABI_VERSION + 1, "wrong-abi-plugin", FLEEB_PLUGIN_AUDIO,
      test_create, test_destroy};

  test_create_count = 0;
  test_destroy_count = 0;

  PluginRegistry registry(test_host());
  check(registry.register_static(&valid_description));
  check(!registry.register_static(&invalid_description));
  void *instance = registry.create("self-test-plugin");
  check(instance != nullptr && test_create_count == 1);
  check(registry.destroy("self-test-plugin", instance) && test_destroy_count == 1);

  FleebHostApi host = make_default_fleeb_host_api();
  void *block = host.alloc.alloc(host.alloc.user_data, 128, alignof(std::max_align_t),
                                 "fleeb-self-test");
  check(block != nullptr);
  check(fleeb_tag_live_bytes("fleeb-self-test") == 128);
  check(fleeb_tag_allocation_count("fleeb-self-test") == 1);

  block = host.alloc.realloc(host.alloc.user_data, block, 128, 256,
                             alignof(std::max_align_t), "fleeb-self-test");
  check(block != nullptr && fleeb_tag_live_bytes("fleeb-self-test") == 256);
  check(fleeb_tag_allocation_count("fleeb-self-test") == 1);

  void *leaked_block = host.alloc.alloc(host.alloc.user_data, 64, alignof(std::max_align_t),
                                        "fleeb-self-test-leak");
  check(leaked_block != nullptr);
  check(!fleeb_tag_has_no_leaks("fleeb-self-test-leak"));
  host.alloc.free(host.alloc.user_data, leaked_block, 64, alignof(std::max_align_t),
                  "fleeb-self-test-leak");
  check(fleeb_tag_has_no_leaks("fleeb-self-test-leak"));

  host.alloc.free(host.alloc.user_data, block, 256, alignof(std::max_align_t),
                  "fleeb-self-test");
  check(fleeb_tag_live_bytes("fleeb-self-test") == 0);
  check(fleeb_tag_allocation_count("fleeb-self-test") == 0);
  check(fleeb_tag_has_no_leaks("fleeb-self-test"));
  return failed == 0 ? 0 : 1;
}
