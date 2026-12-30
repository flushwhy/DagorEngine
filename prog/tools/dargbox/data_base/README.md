# dargbox data_base

Tiny required launch files for dargbox (`settings*.blk`, `.sqconfig`,
`params.blk`, launch scripts) — under 10 KiB total. Staged in git so
`tools-base.7z` is not required.

Copy (overlay) this directory to `tools/dargbox/` before running dargbox.
Xmake does this automatically when building with `--tools=yes`.

Heavy optional payloads (keep out of git, fetch from `tools-base.7z` only when
needed):
- `fonts/NotoSansCJKjp-Regular.otf` (~15.7 MiB) and other dargbox fonts
- `ui/` (~3.7 MiB)
- `sound/*.bank` (~1 MiB)
- `samples_heavy/` (~1.8 MiB)

dargbox is a GUI demo; CLI tools, engine builds and core editors never need
these.
