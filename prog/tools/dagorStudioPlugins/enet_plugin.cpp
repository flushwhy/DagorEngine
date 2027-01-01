#include "plugin_registry.h"

#include <enet/enet.h>

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdarg>
#include <limits>
#include <new>

extern "C" int enet_socket_receive_impl(ENetSocket socket, ENetAddress *address, ENetBuffer *buffers, size_t buffer_count);

extern "C" int enet_socket_receive(ENetSocket socket, ENetAddress *address, ENetBuffer *buffers, size_t buffer_count)
{
  return enet_socket_receive_impl(socket, address, buffers, buffer_count);
}

extern "C" void enet_logf(const char *format, ...)
{
  va_list args;
  va_start(args, format);
  std::vfprintf(stderr, format, args);
  std::fputc('\n', stderr);
  va_end(args);
}

namespace
{
constexpr const char *allocation_tag = "enet";

struct alignas(std::max_align_t) EnetAllocation
{
  size_t size;
};

struct EnetPlugin
{
  FleebAllocApi alloc;
  bool initialized;
};

const FleebAllocApi *active_alloc = nullptr;

void *enet_alloc(size_t size)
{
  if (!active_alloc || size > std::numeric_limits<size_t>::max() - sizeof(EnetAllocation))
    return nullptr;

  const size_t total = sizeof(EnetAllocation) + size;
  void *memory = active_alloc->alloc(active_alloc->user_data, total, alignof(std::max_align_t), allocation_tag);
  if (!memory)
    return nullptr;

  auto *header = static_cast<EnetAllocation *>(memory);
  header->size = total;
  return header + 1;
}

void enet_free(void *memory)
{
  if (!memory || !active_alloc)
    return;

  auto *header = static_cast<EnetAllocation *>(memory) - 1;
  active_alloc->free(active_alloc->user_data, header, header->size, alignof(std::max_align_t), allocation_tag);
}

void enet_no_memory() { std::fprintf(stderr, "[Fleeb ENet] allocation failed\n"); }

void *create_plugin(const FleebHostApi *host)
{
  if (!host || host->abi_version != FLEEB_PLUGIN_ABI_VERSION || !host->alloc.alloc || !host->alloc.free || active_alloc)
    return nullptr;

  void *memory = host->alloc.alloc(host->alloc.user_data, sizeof(EnetPlugin), alignof(EnetPlugin), allocation_tag);
  if (!memory)
    return nullptr;

  auto *plugin = new (memory) EnetPlugin{host->alloc, false};
  active_alloc = &plugin->alloc;

  ENetCallbacks callbacks = {};
  callbacks.malloc = enet_alloc;
  callbacks.free = enet_free;
  callbacks.no_memory = enet_no_memory;

  if (enet_initialize_with_callbacks(ENET_VERSION, &callbacks) != 0)
  {
    active_alloc = nullptr;
    plugin->~EnetPlugin();
    host->alloc.free(host->alloc.user_data, plugin, sizeof(EnetPlugin), alignof(EnetPlugin), allocation_tag);
    return nullptr;
  }

  plugin->initialized = true;
  return plugin;
}

void destroy_plugin(void *instance, const FleebHostApi *)
{
  auto *plugin = static_cast<EnetPlugin *>(instance);
  if (!plugin)
    return;

  if (plugin->initialized)
    enet_deinitialize();

  FleebAllocApi alloc = plugin->alloc;
  plugin->~EnetPlugin();
  active_alloc = nullptr;
  alloc.free(alloc.user_data, plugin, sizeof(EnetPlugin), alignof(EnetPlugin), allocation_tag);
}

const FleebPluginDesc description = {FLEEB_PLUGIN_ABI_VERSION, "enet", FLEEB_PLUGIN_NET, create_plugin, destroy_plugin};

bool run_loopback_test()
{
  ENetAddress server_address = {};
  server_address.host = ENET_HOST_ANY;
  server_address.port = ENET_PORT_ANY;

  ENetHost *server = enet_host_create(&server_address, 1, 1, 0, 0);
  if (!server)
    return false;

  ENetHost *client = enet_host_create(nullptr, 1, 1, 0, 0);
  if (!client)
  {
    enet_host_destroy(server);
    return false;
  }

  ENetAddress target = server->address;
  target.host = ENET_HOST_TO_NET_32(0x7f000001);
  ENetPeer *client_peer = enet_host_connect(client, &target, 1, 0);
  if (!client_peer)
  {
    enet_host_destroy(client);
    enet_host_destroy(server);
    return false;
  }

  bool client_connected = false;
  bool server_connected = false;
  for (int attempt = 0; attempt < 500 && !(client_connected && server_connected); ++attempt)
  {
    ENetEvent event = {};
    if (enet_host_service(client, &event, 1) > 0 && event.type == ENET_EVENT_TYPE_CONNECT)
      client_connected = true;

    event = {};
    if (enet_host_service(server, &event, 1) > 0 && event.type == ENET_EVENT_TYPE_CONNECT)
      server_connected = true;
  }

  if (client_connected)
  {
    enet_peer_disconnect(client_peer, 0);
    enet_host_flush(client);
    ENetEvent event = {};
    enet_host_service(client, &event, 10);
  }
  else
  {
    enet_peer_reset(client_peer);
  }

  const bool tracked_host_memory = fleeb_tag_live_bytes(allocation_tag) > sizeof(EnetPlugin);
  enet_host_destroy(client);
  enet_host_destroy(server);
  return client_connected && server_connected && tracked_host_memory;
}
} // namespace

extern "C" const FleebPluginDesc *fleeb_enet_plugin_entry(void) { return &description; }

int fleeb_enet_plugin_self_test(int &checks, int &failed)
{
  auto check = [&](bool passed) {
    ++checks;
    if (!passed)
      ++failed;
  };

  const FleebHostApi host = make_default_fleeb_host_api();
  {
    PluginRegistry registry(host);
    check(fleeb_enet_plugin_entry()->kind == FLEEB_PLUGIN_NET);
    check(registry.register_static(fleeb_enet_plugin_entry()));

    void *instance = registry.create("enet");
    check(instance != nullptr);
    if (instance)
    {
      check(run_loopback_test());
      check(registry.destroy("enet", instance));
    }
  }

  check(fleeb_tag_live_bytes(allocation_tag) == 0);
  check(fleeb_tag_allocation_count(allocation_tag) == 0);
  check(fleeb_tag_has_no_leaks(allocation_tag));
  return failed == 0 ? 0 : 1;
}
