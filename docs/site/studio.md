---
title: Fleeb Studio
description: The viewport-first design of Fleeb Studio.
---

# Fleeb Studio

Fleeb Studio is a lightweight editor built around the viewport.

The viewport is the main work area. Tools should support the scene without
taking over the screen.

## Two tiers of tools

### 1. Contextual popover

The first tier is a small contextual popover.

It keeps common actions close to the selected object or current tool. It
appears when needed and stays out of the way when it is not.

### 2. Collection Editor

A Collection Editor is planned as the second tier.

It will provide a larger workspace for grouped scene and asset tasks. It is
not a replacement for the viewport.

## Blender owns authoring

Blender remains the authoring tool for detailed 3D work.

Fleeb Studio focuses on engine-side scene work, inspection, and project
workflow. It is not intended to replace Blender's modeling and content tools.

## Design rules

- Keep the viewport central.
- Prefer contextual controls over permanent panels.
- Keep names and actions clear.
- Avoid dense layouts.
- Follow the [Fleeb Studio style guide](https://github.com/flushwhy/DagorEngine/blob/main/prog/tools/dagorStudio/STYLE_GUIDE.md).

## UI theme and Outliner

The editor UI uses a shared theme module in `prog/tools/dagorStudio/ui_theme.h`
and `ui_theme.cpp`. Named design tokens keep the dark slate surfaces, fine
borders, steel-blue focus accent, rounded controls, and spacing consistent
across menus, toolbars, panels, popovers, and the status bar. The module loads
system sans and monospace fonts when available, then falls back to bundled
fonts or ImGui's default font. UI sizing follows the macOS display scale.

The Outliner uses full-width scene rows with a soft hover state, a tinted
selection bar, hierarchy guides, compact type markers, and visibility toggles.
Its search field stays clear, with the object count kept quietly in the footer.

## Floating card layout

The editor uses one slim top bar for menus, the Mode picker, Add, Play, and save
status. Viewport tools sit in one compact floating overlay strip inside the
scene view. The Outliner has no repeated title row, and the floating Inspector
remains contextual rather than permanently docked.

Workspace panels can be dragged by their title tabs, docked beside one another,
and resized with the splitters or window edges. The layout is saved by ImGui
and restored when Studio starts again. Pin the contextual Inspector to make it
a freely movable and resizable panel.

The floating transform popover uses red, green, and blue numeric fields for
X, Y, and Z across Position, Rotation, and Scale. A small RGB orientation
gizmo in the viewport corner tracks the current camera view. The viewport
uses a slate-blue sky fading to a misty horizon, with minor and major grid
lines that soften into distance fog. Asset Drawer
entries use compact type-colored tiles for common asset families.

## Viewport camera controls

Use these controls while the pointer is over the viewport:

- **RMB drag** — look around.
- **Hold RMB + W/A/S/D** — fly forward, left, back, and right.
- **Hold RMB + Q/E** — fly down and up.
- **Shift** — move faster while flying.
- **MMB drag** — orbit around the scene.
- **Shift + MMB drag** — pan the view.
- **Scroll wheel** — zoom in or out.

Adjust **Fly speed** in the floating viewport tool strip to change movement
speed. Camera input stays inside the viewport, so the floating Inspector and Outliner remain
available for normal clicks and text input.
