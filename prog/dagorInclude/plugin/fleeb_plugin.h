#ifndef FLEEB_PLUGIN_H
#define FLEEB_PLUGIN_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define FLEEB_PLUGIN_ABI_VERSION 1u

typedef void *(*fleeb_alloc_fn)(void *user_data, size_t size, size_t align, const char *tag);
typedef void *(*fleeb_realloc_fn)(void *user_data, void *memory, size_t old_size,
                                  size_t new_size, size_t align, const char *tag);
typedef void (*fleeb_free_fn)(void *user_data, void *memory, size_t size,
                              size_t align, const char *tag);

typedef struct FleebAllocApi {
  void *user_data;
  fleeb_alloc_fn alloc;
  fleeb_realloc_fn realloc;
  fleeb_free_fn free;
} FleebAllocApi;

typedef void (*fleeb_log_fn)(void *user_data, int level, const char *message);

typedef struct FleebHostApi {
  uint32_t abi_version;
  FleebAllocApi alloc;
  void *log_user_data;
  fleeb_log_fn log;
} FleebHostApi;

typedef enum FleebPluginKind {
  FLEEB_PLUGIN_NET = 0,
  FLEEB_PLUGIN_AUDIO = 1,
  FLEEB_PLUGIN_UI = 2,
  FLEEB_PLUGIN_GPU_SDK = 3
} FleebPluginKind;

typedef void *(*fleeb_plugin_create_fn)(const FleebHostApi *host);
typedef void (*fleeb_plugin_destroy_fn)(void *instance, const FleebHostApi *host);

typedef struct FleebPluginDesc {
  uint32_t abi_version;
  const char *name;
  FleebPluginKind kind;
  fleeb_plugin_create_fn create;
  fleeb_plugin_destroy_fn destroy;
} FleebPluginDesc;

typedef const FleebPluginDesc *(*fleeb_plugin_entry_fn)(void);

#ifdef __cplusplus
}
#endif

#endif
