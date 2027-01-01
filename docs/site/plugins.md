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
| plugin_rive | Rive UI with a headless software overlay | Off |

### Rive UI

The plugin_rive option builds the opt-in UI plugin. The current implementation
provides a deterministic 64 × 64 RGBA software overlay, advances an animation
frame timer, and runs without a window, GPU, or display server. The Studio
self-test loads it through PluginRegistry, renders multiple frames, checks
that pixel data is present, and verifies the rive allocation tag returns to
zero after shutdown.

The Rive C++ runtime (rive-cpp) is optional and is not vendored in this
repository. If you have built or installed it separately, set
RIVE_CPP_INCLUDE_DIR to the directory containing rive/file.hpp when
configuring Xmake. A vendored include tree at
prog/3rdPartyLibs/rive-cpp/include is detected automatically. Set
RIVE_CPP_LIBRARY to a built runtime library file if your SDK build requires
explicit linking. The plugin then compiles its guarded runtime integration hook. Without those
settings, the software RGBA overlay is the complete backend and no external
package is downloaded.

Enable only the integration your build needs. These options do not make
external packages mandatory.

## Keep the boundary plain

Use C-compatible structs, fixed-width values, opaque handles, and function
pointers in the ABI. Keep C++ implementation details inside the plugin.

See the [source ABI header](https://github.com/flushwhy/DagorEngine/blob/main/prog/dagorInclude/plugin/fleeb_plugin.h)
and [Xmake build guide](https://github.com/flushwhy/DagorEngine/blob/main/BUILD_XMAKE.md).