---
layout: home
title: Fleeb Engine
titleTemplate: Fleeb Engine and Fleeb Studio
description: A modernized, cross-platform DagorEngine foundation with a focused editor.
hero:
  name: Fleeb Engine
  text: A modern engine foundation. A viewport-first studio.
  tagline: Cross-platform Xmake builds, a stable C plugin boundary, and tracked memory.
  actions:
    - theme: brand
      text: Get started
      link: /getting-started
    - theme: alt
      text: Explore Fleeb Studio
      link: /studio
features:
  - title: Cross-platform builds
    details: Configure Windows, macOS, and Linux with Xmake.
  - title: Clear plugin boundary
    details: C++20 engine code with a plain C11/C17 plugin ABI.
  - title: Tracked allocations
    details: Atomic live-byte accounting through FleebAllocApi.
  - title: Viewport-first editor
    details: Contextual tools keep the viewport at the center.
---

# Fleeb Engine

A modernized, cross-platform engine foundation with a focused editor.

Fleeb Engine builds on DagorEngine. Fleeb Studio gives projects a clear,
viewport-first place to work.

<div class="hero-actions">
  <a class="VPButton medium brand" href="./getting-started">Get started</a>
  <a class="VPButton medium alt" href="./studio">Explore Fleeb Studio</a>
</div>

## Built around clear foundations

- **Cross-platform Xmake builds.** One build entry point for Windows, macOS,
  and Linux.
- **Clear language boundaries.** C++20 for engine and Studio code. A plain
  C11/C17 ABI for plugins.
- **Tracked memory.** Plugin allocations go through FleebAllocApi, so live
  bytes and leaks can be measured.
- **Viewport-first editing.** The viewport stays central. Context tools appear
  when they are needed.

## Start here

- [Build Fleeb Engine](./getting-started)
- [Fleeb Studio design](./studio)
- [Plugin ABI and options](./plugins)
- [CI and reliability](./reliability)

## Upstream credit

Fleeb Engine and Fleeb Studio are based on DagorEngine by Gaijin Entertainment.
The upstream BSD-3-Clause license and original notices remain in place.
Read [NOTICE.md](./attribution) and the repository's
[LICENSE](https://github.com/flushwhy/DagorEngine/blob/main/LICENSE).

<small>Legacy material remains available in the [Legacy API Reference](/DagorEngine/reference/).</small>