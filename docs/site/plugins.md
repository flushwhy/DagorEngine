---
title: Plugins and ABI
description: The Fleeb C plugin ABI, registry, and allocation tracking.
---

# Plugins and ABI

Fleeb plugins use a small C ABI. The boundary is designed to stay stable and
simple.

## Language standards

- **Engine and Fleeb Studio:** C++20.
- **Plugin ABI header:** plain C11/C17.

The ABI is defined in
[prog/dagorInclude/plugin/fleeb_plugin.h](https://github.com/flushwhy/DagorEngine/blob/main/prog/dagorInclude/plugin/fleeb_plugin.h).
Keep this header valid C. Do not expose C++ classes, templates, or standard
library types across the boundary.

## PluginRegistry

PluginRegistry loads and manages plugin instances. Plugins declare their
kind and lifecycle entry points through the C ABI.

The registry owns the plugin lifecycle. Plugins should release their resources
during shutdown.

## FleebAllocApi

Plugins receive allocation functions through FleebAllocApi.

The registry tracks allocations atomically. It can report live bytes and
detect allocations that remain when a plugin shuts down.

Use the dedicated allocator tag for each plugin. For example, the ENet plugin
uses the enet tag. Route plugin-owned allocations through this API so the
registry can account for them.

## Opt-in plugin flags

All plugin flags are disabled by default.

| Xmake option | Integration | Default |
| --- | --- | --- |
| plugin_enet | ENet and daNet networking | Off |
| plugin_steamaudio | miniaudio and Steam Audio | Off |
| plugin_rive | Rive UI | Off |

Enable only the integration your build needs. These options do not make
external packages mandatory.

## Keep the boundary plain

Use C-compatible structs, fixed-width values, opaque handles, and function
pointers in the ABI. Keep C++ implementation details inside the plugin.

See the [source ABI header](https://github.com/flushwhy/DagorEngine/blob/main/prog/dagorInclude/plugin/fleeb_plugin.h)
and [Xmake build guide](https://github.com/flushwhy/DagorEngine/blob/main/BUILD_XMAKE.md).