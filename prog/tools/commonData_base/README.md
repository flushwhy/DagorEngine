# commonData_base

Minimal required static defaults for the editors/tools, staged in git so a
fresh checkout no longer needs `tools-base.7z` for core engine, CLI tool and
editor builds.

Copy (overlay) this directory to `tools/dagor_cdk/commonData/` before running
editors. Xmake does this automatically when building with `--tools=yes`.

Contents: `.blk` configs (`default.dynFont.blk`, `startup_editors.blk`,
`postfx.blk`, `mat_params.blk`, `mat_shaders.blk`, `_default_grass.blk`),
`fonts/`, `icons/`, `tex/`, `graphEditor/`, `themes/`, `isoLightEnvi/`
(~5.7 MiB).

Not included (build-generated, compiled during tool builds):
`guiShaders*.shdump.bin` — produced by
`prog/tools/sceneTools/guiShaders_commonData/compile_gui_shaders_*.cmd`.

Not included (heavy, optional): `brushes/*.r16` (~11 MiB). Fetch from
`tools-base.7z` if you need brush presets in daEditor.
