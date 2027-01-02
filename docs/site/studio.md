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

Workspace panels are independent floating windows. Drag any panel by its title
bar and resize it from any edge or corner. Panel positions and sizes are saved
and restored when Studio starts again. Pin the contextual Inspector to move and
resize it as a separate window.

The floating transform popover uses red, green, and blue numeric fields for
X, Y, and Z across Position, Rotation, and Scale. A small RGB orientation
gizmo in the viewport corner tracks the current camera view. The viewport
uses a slate-blue sky fading to a misty horizon, with minor and major grid
lines that soften into distance fog. The right column stacks the Outliner above
a compact Assets list, leaving the 3D Viewport full-height down to the status bar.

## Viewport camera controls

Camera input belongs to the 3D canvas, even though ImGui captures the mouse
for the floating Viewport window. Text fields and other panels keep their own
input. Click the canvas to focus it for keyboard flight.

- **RMB drag** — orbit / look around.
- **Hold RMB + W/A/S/D** — fly forward, left, back, and right.
- **Hold RMB + Q/E** — fly down and up.
- **W/A/S/D + Q/E** — fly while the viewport is focused.
- **Alt + LMB drag** — orbit with a trackpad-friendly gesture.
- **Shift + Alt + LMB drag** — pan without a middle mouse button.
- **MMB drag** — pan.
- **Alt + RMB drag** — zoom in or out.
- **Scroll wheel / two-finger trackpad scroll** — zoom in or out.
- **Shift** — move faster while flying.

Adjust **Fly speed** in the floating viewport tool strip to change movement
speed. Camera keys stop while a text field is active and pointer gestures do
not leak into the Outliner or pinned Inspector.


## Context popovers

Single-click an object in the Viewport or Outliner to select it. Double-click
an object to open its floating Inspector beside the pointer. Double-click empty
space in the Viewport to open Quick Context with Add Box, Add Light, Add Camera,
Add Empty Node, Frame Selected, and Reset Camera actions. Option/Alt or Shift
modifiers keep their camera gesture meaning and do not open a popover.

Unpinned popovers close with Esc, a close button, or a click outside. Pin the
Inspector to keep it open as a separate movable window.


## Editor layout and transform gizmos

The Viewport, Outliner, Assets, and status bar use a flush, proportional
flex layout by default. Drag the 1 px hairline dividers to resize the Viewport
against the right column, or Outliner against Assets. Panes scale with the OS
window while keeping sensible minimum sizes. Assets stays below Outliner;
the Viewport reaches the status bar unless Output Log is opened from it.
Choose **View → Unlock Layout** only when you want freely movable panels. Contextual Inspector popovers remain
independently movable when pinned.

Select an object and choose **Move**, **Rotate**, or **Scale** in the viewport
tool strip. Drag the red X, green Y, or blue Z handle to edit that axis. Move
respects Grid snap; Scale keeps every axis above its minimum size. Each drag is
one Undo step and marks the scene as unsaved.


## Viewport shading

The viewport includes **MatCap** shading for quick blockout and shape reading,
alongside the light-tested **Lit**, **Unlit**, and **Wireframe** modes. MatCap
uses four built-in procedural presets: Studio Clay, Cool Slate, Warm Terracotta,
and Aged Brass. They are generated locally from view-space surface normals;
no external assets or downloads are needed. Lit and MatCap views also use soft
contact shadows on the ground plane, warm-sky / cool-ground hemisphere fill,
and a subtle Fresnel rim to help objects sit clearly in the scene.


### Neutral charcoal theme and status

Studio uses a calm matte-charcoal interface with restrained blue selection accents, soft mint scene markers, and sky-blue asset folders. The bottom status strip shows compact error and warning count pills beside the save state.


## Embedded Play mode

Press **Play** or **F5** to run the current scene inside Studio. Studio snapshots
SceneDoc in memory before starting; the saved scene file is never changed by
runtime movement. A named Player, Hero, or Character is bound first, then the
selected object or first scene object. Empty scenes use a gentle camera-move
fallback. Use **W/A/S/D** to move, **Space** to jump, and **Shift** to sprint.
The simulation advances at a fixed 60 Hz with simple gravity and a Y=0 ground
plane. Saving is disabled while Play is active. Press **Stop**, **Esc**, or **F5**
again to end the session. Stop restores the exact editor scene, selection, dirty
state, and camera from the snapshot.

## Dagor DataBlock files and viewport state

The Assets panel opens `.blk` files in a read-only structured preview. The
preview shows nested blocks and typed values, reports parse errors with a line
number, and offers **Import to Scene** for level, entity, and light files.
File → Import selected `.blk` imports the last selected file, or the first
`*.level.blk` found under the project's `levels/` folder.

Studio uses a small C++20 text DataBlock reader in its standalone target. It
handles nested blocks, typed parameters, quoted names and strings, comments,
and common array/matrix values. It does not resolve Dagor `import` directives
or expand ECS templates; those source references remain visible in the preview.

SceneDoc JSON stores the viewport shading mode and MatCap preset with the
editor view. Older scenes default to MatCap with Studio Clay.


## City Walk Test

Open **File → Open Demo → City Walk Test** for a dusk city block with an intersection, raised sidewalks, eight building masses, warm streetlamps, and street props. Press **F5** (or Play) to enter the walk test. Use **WASD** to walk, **Shift** to sprint, **Space** to jump, and hold **right mouse** while moving the mouse to turn. Press **Esc** or **F5** to stop. The Play status bar shows FPS, frame time, heading, and player position.

Custom Radiance RGBE `.hdr` maps or panoramic `.png`, `.jpg`, `.jpeg`, and `.bmp` images can be placed in `templates/minimal_workspace/assets/hdri/`; the built-in twilight panorama remains the fallback when no valid file is present. Keep large HDR assets outside Git unless they are intentionally small and licensed for redistribution.

## Importing Blender meshes

Export a model from Blender as glTF 2.0 binary (`.glb`), then open the Asset Drawer and select the file. Fleeb Studio shows mesh, vertex, triangle, and bounds information; choose **Import to Scene** to add it as a mesh node. The asset path and node transform are saved with the scene, so keep the referenced file in place when moving a project.

For scene conventions, use object names beginning with `SM_` for static meshes, `COL_` for collision geometry, `SOC_` for socket markers, `SPAWN_` for spawn points, and `LIGHT_` for lights. These prefixes make exported Blender scenes easier to organize and map into an engine workflow.
