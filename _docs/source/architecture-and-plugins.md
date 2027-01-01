# Fleeb Architecture and Plugins

## Fleeb Studio: viewport first

Fleeb Studio uses a two-tier editor design.

1. **Viewport and contextual tools.** The viewport is the main work surface.
   A contextual popover keeps nearby actions close to the selected object or
   active tool.
2. **Collection Editor.** A dedicated Collection Editor is planned as the
   next focused editing surface. It will provide a structured view of scene
   collections without turning the main window into a wall of panels.

Blender remains the authoring application for detailed asset creation.
Fleeb Studio focuses on project and scene work around those assets. It is not
intended to replace Blender's modeling and content-authoring tools.

## Plugin ABI

The public plugin contract is a plain C header:

    prog/dagorInclude/plugin/fleeb_plugin.h

The ABI uses C-compatible structs, function pointers, fixed-width integers,
and opaque instance pointers. It does not expose C++ classes, templates, or
standard-library types across the plugin boundary.

The header is suitable for **C11 and C17**. C++ plugins can include it through
its extern "C" guards.

A plugin describes its ABI version, name, kind, create function, and destroy
function with FleebPluginDesc. The host provides FleebHostApi, including
logging and memory functions.

## PluginRegistry and memory tracking

Fleeb Studio's PluginRegistry registers static plugins or loads dynamic
libraries. It creates and destroys plugin instances through the shared ABI.

Plugins should allocate through FleebAllocApi. The host tracks allocation
bytes and allocation counts by tag. The counters use atomic operations, so
independent plugin allocations can update the totals safely.

The plugin name is the default allocation tag. When an instance is destroyed,
the registry checks that the tag has no live bytes or allocations left.
This makes leaks visible at plugin shutdown instead of leaving them hidden
inside the editor process.

## Language standards

| Area | Standard |
| --- | --- |
| Engine and Fleeb Studio code | C++20 |
| fleeb_plugin.h public ABI | Plain C11/C17 |

Keep the public header C-compatible. Keep implementation details in the
plugin's C++ source.

## Optional integrations

These Xmake options are **off by default**. The normal Fleeb Studio build does
not require their SDKs or integration libraries.

| Option | Integration | Default |
| --- | --- | --- |
| plugin_enet | ENet / daNet networking | Off |
| plugin_steamaudio | Steam Audio integration | Off |
| plugin_rive | Rive UI integration | Off |

Enable an integration only when its plugin implementation and any required
vendor files are available in your checkout. Do not enable optional plugins
just to build Fleeb Studio.

## Style guide

Follow the
STYLE_GUIDE.md <https://github.com/flushwhy/DagorEngine/blob/main/prog/tools/dagorStudio/STYLE_GUIDE.md>_
for Fleeb Studio C++ naming, structure, formatting, and readability.