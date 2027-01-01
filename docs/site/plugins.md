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
| plugin_enet | ENet and daNet networking (implemented) | Off |
| plugin_steamaudio | miniaudio audio engine; optional Steam Audio context/HRTF | Off |
| plugin_rive | Rive UI with a headless software overlay | Off |


### Networking: ENet

`plugin_enet` is implemented and was merged in PR #10. It uses the vendored
ENet source and is covered by the Studio self-test with a local loopback
connection.

### Audio: miniaudio and Steam Audio

`plugin_steamaudio` builds the opt-in Fleeb audio adapter. It uses the vendored
miniaudio 0.11.23 header and does not need a physical audio device: the engine
runs in no-device mode and can render mixer frames for deterministic CI tests.
The self-test loads it through PluginRegistry, renders a headless 440 Hz tone,
shuts it down, and checks that the `steamaudio` allocation tag has no live bytes.
The new plugin target does not link FMOD.

Steam Audio is an optional extension, not a required dependency. The Steam
Audio SDK (`phonon.h` and its `phonon` library) is not vendored in this tree.
When installed separately, set `STEAMAUDIO_INCLUDE_DIR` and
`STEAMAUDIO_LIBRARY_DIR` while configuring Xmake. If both `phonon.h` and the
platform `phonon` library are found, the adapter also initializes a Steam Audio
context and default HRTF. This establishes the optional SDK lifecycle; routing
miniaudio voices through Steam Audio spatial effects can be added without
changing the plugin ABI. If SDK initialization fails, miniaudio remains usable.
Without those paths, the miniaudio backend still builds and runs normally. No
SDK or binary is downloaded by the build.

Enable only the integration your build needs. These options do not make
external packages mandatory.

## Keep the boundary plain

Use C-compatible structs, fixed-width values, opaque handles, and function
pointers in the ABI. Keep C++ implementation details inside the plugin.

See the [source ABI header](https://github.com/flushwhy/DagorEngine/blob/main/prog/dagorInclude/plugin/fleeb_plugin.h)
and [Xmake build guide](https://github.com/flushwhy/DagorEngine/blob/main/BUILD_XMAKE.md).