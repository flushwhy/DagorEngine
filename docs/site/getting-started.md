---
title: Getting started
description: Configure, build, and test Fleeb Engine with Xmake.
---

# Getting started

Fleeb Engine uses Xmake for its cross-platform build.

The engine uses **C++20 by default**. Optional plugin and GPU SDK integrations
are off unless you turn them on.

## Requirements

- **Windows x86_64:** Xmake and a supported Visual Studio C++ toolchain.
- **macOS ARM64:** Xmake and the Xcode command-line tools.
- **Linux x86_64:** Xmake and a C++20 compiler toolchain.

See [BUILD_XMAKE.md](https://github.com/flushwhy/DagorEngine/blob/main/BUILD_XMAKE.md)
for the current port status and platform notes.

## Choose your build

The helper below creates the configure command for your platform. Plugin
switches are optional and stay off by default.

<XmakeBuilder />

## Build and test

Run these commands from the repository root:

~~~sh
xmake build dagor-studio
dagor-studio --self-test
~~~

If the executable is not on your PATH, run it from the Xmake output directory
for your platform.

## Optional GPU SDK integrations

These six GPU SDK options are all off by default:

| Option | Integration |
| --- | --- |
| nvapi | NVIDIA NVAPI |
| ffx | AMD FidelityFX |
| agility | Direct3D Agility SDK |
| aftermath | NVIDIA Nsight Aftermath |
| ags | AMD GPU Services |
| streamline | NVIDIA Streamline |

FMOD is a separate optional audio SDK flag. None of these SDKs are required
for the default build.

## Optional plugins

- plugin_enet — implemented ENet and daNet networking integration.
- plugin_steamaudio — vendored miniaudio audio engine with headless tone/mixer
  support; the Steam Audio SDK is optional.
- plugin_rive — software-rendered RGBA UI overlay with an optional
  rive-cpp runtime hook.

All plugin options are disabled by default. Enabling an option does not
download an external SDK or package. See [Plugins and ABI](./plugins) for the
optional Steam Audio and Rive SDK setup and allocation tracking details.

## More detail

- [Build guide](https://github.com/flushwhy/DagorEngine/blob/main/BUILD_XMAKE.md)
- [Plugin ABI](./plugins)
- [Style guide](https://github.com/flushwhy/DagorEngine/blob/main/prog/tools/dagorStudio/STYLE_GUIDE.md)