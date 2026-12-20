# Building with Xmake (Windows x64, incremental scaffold)

`xmake.lua` at the repo root is an **incremental** port of the Jam build
(`prog/_jBuild`). Jam remains the reference build and is untouched — read its
Jamfiles for the exact defines/include dirs/codegen steps of each target.

## Commands

```sh
xmake f -y                      # configure: Windows x64, MSVC, latest installed Win 10/11 SDK
xmake                           # build the default targets (core static libs)
xmake -y --all                  # or: xmake build <target> for a specific one
xmake project -k compile_commands  # generate compile_commands.json (clangd/IDE tooling)
```

Useful config flags (all boolean, default `false` unless noted):

| flag | meaning |
|------|---------|
| `--samples=yes` | build `physTest` scaffold (cannot link yet, see below) |
| `--tools=yes` | enables tools staging (`xmake build stage_tools_data`) |
| `--blkeditor=yes` | blkEditor intent on Windows; warns if `Scintilla.dll`/`Lexilla.dll` are missing |
| `--dx12=yes` / `--vulkan=yes` | driver targets (not yet ported; options reserved) |
| `--fmod/--nvapi/--ffx/--agility/--aftermath=yes` | optional vendor SDK integrations (default off; none are required) |
| `--clangcl=yes` | use clang-cl instead of MSVC |

`xmake f -y` succeeds without Win 8.1 SDK, VS 2019, or any vendor SDK: it picks
the newest installed MSVC toolset and the newest installed Windows 10/11 SDK
automatically (MSVC `cl.exe` + SDK are the only hard requirements).

## Ported and verified (Windows x64, MSVC 14.44 + SDK 10.0.26100)

Static libs, built from the exact Jamfile source lists / defines / include dirs:

- `eastl`, `minhook`, `dlmalloc` (3rd-party)
- `kernel` (incl. `dagorHwBreakpoint` + minhook for dev config)
- `baseUtil`, `math`, `messageBox`, `osApiWrappers`, `startup`, `memory`,
  `daProfiler`, `gpuProfilerStub`, `buildStamp`

All of the above **compile**; linking an executable against the core set still
awaits `ioSys`/`perfMon` and their arc-lib deps (see the game-slice note).

Global flags mirror `prog/_jBuild/windows/vc17-sets.jam` (Config=dev): static
CRT (`/MT`), `/J`, `/EHsc`, `/GR-`, SSE4, `_TARGET_*` defines, `DAGOR_DBGLEVEL=1`,
forced include `memory/dag_memBase.h`, base include dirs
(`prog/dagorInclude`, `prog/1stPartyLibs`, `prog/3rdPartyLibs`, EASTL).
`xmake release` == Jam `Config=dev`; `xmake debug` == Jam `Config=dbg`.

## Game slice: Black Powder & Brass (`games/black_powder/`)

Opt-in via `--games=y`:

```sh
xmake f --games=y -y
xmake build black_powder black_powder_sim_test   # (build one target per command)
xmake run black_powder_sim_test                  # 52-check pure-sim unit tests
black_powder.exe --headless-sim                  # displayless full-run verify (PASS/FAIL)
black_powder.exe                                 # windowed slice (run from games/black_powder so config/game.cfg is found)
```

Round 1 contents: Hub (Gunsmith kit-swap + Bounty Board with the `damp_powder`
affix) -> seeded 3-room Strike (`entry -> combat -> boss`, deterministic
`stitch_rooms`) -> boss (cone volley + charge/slam telegraphs) -> run summary ->
Hub. Isometric camera (fixed 45° Camera2D), WASD + mouse aim, dash; all four
class kit stubs playable (loaded barrels FSM, saber cleave w/ knockback, snare
slow/pin zone, walking-baby-mortar pet with braced AoE lobs); 1 enemy archetype
(melee + ranged variant); minimal HUD. Rendering = raylib (fetched by xmake,
no vendor SDKs); the sim layer (`src/sim/`) is pure C++20 with zero engine
coupling and unit-tested standalone.

Engine integration: physTest's dep set (`kernel, baseUtil, math, osApiWrappers,
startup` + `memory, daProfiler, gpuProfilerStub, buildStamp`) still cannot LINK
standalone — the chain bottoms out in `ioSys`(+`dataBlock`, `hash`) and
`perfMon`, which pull the arc libs (`zlib-ng`, `zstd`, `lzma-9.20`, `brotli`).
The game therefore builds standalone this round; re-attach the engine with a
single `add_deps(...)` in `games/black_powder/xmake.lua` once that closure is
ported.

## physTest — first runnable target (scaffold, not yet linking)

`prog/samples/physTest/jamfile-phys-test` pulls a much larger graph. Ported so
far: `kernel`, `baseUtil`, `math`, `osApiWrappers`(+`messageBox`), `startup`,
`eastl`, `minhook`. Remaining libs to port (Windows x64 closure, computed from
the Jamfiles):

```
engine/memory, engine/ioSys(+dataBlock), engine/lib3d(+moc_avx), engine/image,
engine/shaders, engine/guiBase, engine/workCycle, engine/scene, engine/coreUtil,
engine/drv/drv3d_pc_multi, engine/drv/hid_mouse, engine/drv/hid_keyboard,
engine/drv/hid_nulldrv, engine/drv/vr_device(+emulator/openXr/nullVrDevice),
engine/drv/shadersMetaData, engine/drv/drv3d_commonCode, engine/phys/physCommon,
engine/perfMon(+daProfiler,gpuProfilerStub), engine/consoleProc, engine/lowLatency,
engine/heightMapLand, engine/daBVH, engine/profilerTracker, engine/imgui(+stub,util),
engine/gameRes, engine/memory/rtlOverride,
gameLibs/heightmap, gameLibs/frustumCulling, gameLibs/ecs/input,
gameLibs/frameTimeMetrics, gameLibs/imguiInput(+stub), gameLibs/render/omm,
gameLibs/daInput, samples/commonFramework,
tools/libTools/shaderResBuilder, tools/libTools/dagFileRW, tools/libTools/util,
3rdPartyLibs: hash(+BLAKE3), arc/lzma-9.20, arc/brotli, arc/lz4,
convert/detex, convert/fastDXT, convert/ispc_texcomp, image/jpeg-6b,
image/libpng-1.4.22, image/imageresampler, meshoptimizer, binPack2D,
freetype/freetype-2.8, freetype/harfbuzz-2.6.4, regExp, cachesim, udis86,
imgui, memAllocators/dlmalloc, memAllocators/mimalloc, phys/bullet-3
```

`daEditor3x` (`prog/tools/sceneTools/daEditorX`) and `AssetViewer`
(`prog/tools/AssetViewer`) additionally need the tools-layer libs
(`tools/libTools/EditorCore`, `propPanel`, `winGuiWrapper`, `coolConsole`,
`dagKernel`…) — read their Jamfiles when porting; the list above covers the
common engine substrate both build on.

Note: several of these use Jam-side codegen (ECS `.es` gen via
`prog/_jBuild/_scripts/gen_es.py`, ISPC, shader dumps) — port those rules with
the lib that owns them.

## Tool data staging (no more mandatory `tools-base.7z`)

`tools/` is gitignored and was previously populated only by unpacking
`tools-base.7z`. The required minimal defaults now live in git:

- `prog/tools/commonData_base/` → copied (overlay) to `tools/dagor_cdk/commonData/`
  (~5.7 MiB: `.blk` configs, `fonts/`, `icons/`, `tex/`, `graphEditor/`,
  `themes/`, `isoLightEnvi/`)
- `prog/tools/dargbox/data_base/` → copied (overlay) to `tools/dargbox/`
  (~9 KiB: `settings*.blk`, `.sqconfig`, `params.blk`, launch scripts)

Run `xmake build stage_tools_data` (or build any future tools target — they
should `add_deps("stage_tools_data")`). The copy is an overlay: build-generated
files (`guiShaders*.shdump.bin`) are never removed or overwritten.

Optional/heavy payloads stay out of git and out of default builds:

- `Scintilla.dll` / `Lexilla.dll` (2.25 MiB, Windows-only, no source in repo):
  needed only by `blkEditor`; stage manually from `tools-base.7z` into
  `tools/dagor_cdk/windows-x86_64/` when building it.
- `commonData/brushes/*.r16` (~11 MiB), `dargbox` fonts (~19 MiB incl.
  `NotoSansCJKjp-Regular.otf`), `dargbox/ui/`, `dargbox/sound/*.bank`,
  `dargbox/samples_heavy/`: only needed for the full daEditor brush set or the
  dargbox GUI demo; fetch from `tools-base.7z` when actually needed.

Core engine, CLI tools, and the core editors build and run without any of them.
`tools-base.7z` remains useful for the full editor experience but is **no longer
required** to build.

## Jam coexistence

- `prog/platform.jam` (written by `make_devtools.py`) still drives Jam; Xmake
  ignores it.
- Jam fatal checks for optional SDKs (NVAPI, FidelityFX, Agility) are now
  warnings with stub fallbacks; mobile/Max targets in
  `prog/tools/build_dagor_cdk_mini.cmd` are opt-in via `DAGOR_CDK_EXP=1` and
  `DAGOR_CDK_MAXPLUG=1`.
- Default Windows arch flipped to `x86_64` in `prog/_jBuild/defPlatform.jam`;
  pass `-sPlatformArch=x86` for legacy 32-bit Jam builds.
