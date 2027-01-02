-- DagorEngine — incremental Xmake scaffold (Windows x64 first slice).
-- Jam (prog/_jBuild) remains the reference build; this file ports targets
-- incrementally. Flags below mirror prog/_jBuild/windows/vc17-sets.jam
-- (Config=dev equivalent) and clang-cpp.jam.

set_project("DagorEngine")
set_xmakever("2.9.0")

-- raylib is used by the standalone Fleeb Studio window and renderer.
add_requires("raylib")

---------------------------------------------------------------- options ----
option("dx12")      set_default(false) set_showmenu(true) set_description("Enable DX12 driver target (optional; Agility SDK not required since it falls back to Win SDK d3d12.h)") option_end()
option("vulkan")    set_default(false) set_showmenu(true) set_description("Enable Vulkan driver target (not yet ported)") option_end()
option("fmod")      set_default(false) set_showmenu(true) set_description("Enable FMOD audio (requires FMOD SDK in devtools)") option_end()
option("nvapi")     set_default(false) set_showmenu(true) set_description("Enable NVAPI extras (requires nvapi SDK in devtools)") option_end()
option("ffx")       set_default(false) set_showmenu(true) set_description("Enable FidelityFX upscalers (requires FidelityFX SDK in devtools)") option_end()
option("agility")   set_default(false) set_showmenu(true) set_description("Prefer Agility SDK d3d12.h over the Windows SDK one") option_end()
option("aftermath") set_default(false) set_showmenu(true) set_description("Enable Nsight Aftermath GPU crash tracking (requires SDK in devtools)") option_end()
option("ags")      set_default(false) set_showmenu(true) set_description("Enable AMD AGS support (requires AGS SDK in devtools)") option_end()
option("streamline") set_default(false) set_showmenu(true) set_description("Enable NVIDIA Streamline support (requires SDK in devtools)") option_end()
option("tools")     set_default(false) set_showmenu(true) set_description("Build CDK tools/editors and stage tool data into tools/") option_end()
option("blkeditor") set_default(false) set_showmenu(true) set_description("Build blkEditor on Windows (stages Scintilla.dll/Lexilla.dll when available)") option_end()
option("samples")   set_default(false) set_showmenu(true) set_description("Build samples (physTest; still needs the remaining libs listed in BUILD_XMAKE.md)") option_end()
option("clangcl")   set_default(false) set_showmenu(true) set_description("Use clang-cl instead of MSVC") option_end()
option("plugin_enet") set_default(false) set_showmenu(true) set_description("Build the opt-in ENet networking plugin (vendored source only)") option_end()
option("plugin_steamaudio") set_default(false) set_showmenu(true) set_description("Build the opt-in headless miniaudio audio plugin; Steam Audio SDK is optional") option_end()
option("plugin_rive") set_default(false) set_showmenu(true) set_description("Build the opt-in Rive UI plugin with a headless RGBA overlay fallback") option_end()

---------------------------------------------------------------- globals ----
add_rules("mode.debug", "mode.release")

-- Dagor Engine build defaults shared by every platform.
set_languages("c17", "c++20")

if is_plat("macosx") and is_arch("arm64") then
    -- Match prog/_jBuild/macOS/clang-sets.jam for Apple Silicon.
    add_defines(
        "_TARGET_PC=2",
        "_TARGET_PC_MACOSX=2",
        "_TARGET_APPLE=1",
        "_TARGET_64BIT",
        "_TARGET_ARCH_ARM64",
        "_TARGET_SIMD_NEON",
        "ARM_NEON_GCC_COMPATIBILITY",
        "__MACOSX__",
        "_TARGET_STATIC_LIB")
    add_cxxflags("-include supp/dag_compatibility_defines_posix.h", {force = true})
end

if is_plat("windows") then
    if get_config("clangcl") then set_toolchains("clang-cl") else set_toolchains("msvc") end
    if is_mode("debug") then set_runtimes("MTd") else set_runtimes("MT") end -- jam builds use static CRT
    add_defines(
        "WINVER=0x0A00",
        "_WIN32_WINNT=0x0A00",
        -- from _DEF_C_CMDLINE in vc17-sets.jam (x86_64, SSE4)
        "WIN64", "_TARGET_64BIT", "_TARGET_ARCH_X86_64",
        "_TARGET_PC=1", "_TARGET_PC_WIN=1", "_TARGET_SIMD_SSE=4",
        "WIN32_LEAN_AND_MEAN", "_USE_MATH_DEFINES", "NOMINMAX",
        "_ALLOW_KEYWORD_MACROS", "DELAYIMP_INSECURE_WRITABLE_HOOKS",
        "_TARGET_STATIC_LIB") -- KernelLinkage ?= static

    if is_mode("debug") then
        add_defines("DAGOR_DBGLEVEL=2")
        add_cxflags("/Od", "/RTC1")
    else
        -- xmake "release" == jam Config=dev: optimized + debug info + asserts level 1
        add_defines("DAGOR_DBGLEVEL=1", "NDEBUG")
        add_cxflags("/O2", "/Zi", "/FS", "/Gy", "/Gw")
    end

    -- dev/dev builds keep exceptions on, RTTI off (defaults.jam)
    add_cxflags("/EHsc", "/GR-")
    add_defines("DAGOR_EXCEPTIONS_ENABLED")
    -- CheckedContainers ?= yes (dev)
    add_defines("_DEBUG_TAB_", "EASTL_DEBUG", "EASTL_DEBUGPARAMS_LEVEL=0", "EASTL_NAME_ENABLED=0")

    add_cxflags("/J", "/Zc:forScope", "/Zc:inline", "/bigobj", "/Zc:wchar_t")
    -- default Windows link libs (msvc-link.jam _WIN_LIBS)
    add_syslinks("user32", "ole32", "kernel32", "gdi32", "winmm", "dbghelp")
    -- forced preinclude, resolves via prog/dagorInclude (mirrors -FImemory/dag_memBase.h)
    add_cxxflags("/FImemory/dag_memBase.h", {force = true})
end

-- base include path shared by every target (from _CPP_BASE_INCLUDES, vc17-sets.jam)
function dagor_base_includes()
    local root = os.projectdir()
    add_includedirs(
        path.join(root, "prog/dagorInclude"),
        path.join(root, "prog/1stPartyLibs"),
        path.join(root, "prog/3rdPartyLibs"),
        path.join(root, "prog/3rdPartyLibs/eastl/include"))
end

---------------------------------------------------------------- 3rdparty ----
target("eastl")
    set_kind("static")
    dagor_base_includes()
    add_includedirs("prog/3rdPartyLibs/eastl/include")
    add_files("prog/3rdPartyLibs/eastl/source/*.cpp")
    add_files("prog/3rdPartyLibs/eastl/mem.cpp", "prog/3rdPartyLibs/eastl/snprintf.cpp")
target_end()

target("minhook")
    set_kind("static")
    dagor_base_includes()
    add_files("prog/3rdPartyLibs/minhook/src/hde/hde32.c", "prog/3rdPartyLibs/minhook/src/hde/hde64.c",
              "prog/3rdPartyLibs/minhook/src/buffer.c", "prog/3rdPartyLibs/minhook/src/hook.c",
              "prog/3rdPartyLibs/minhook/src/trampoline.c")
target_end()

------------------------------------------------------- core engine libs ----
target("kernel")
    set_kind("static")
    set_basename("engine/kernel")
    dagor_base_includes()
    add_includedirs("prog/engine/sharedInclude")
    add_defines("__B_KERNEL_LIB", "__B_NO_MEM_BASE_INCLUDE")
    add_files("prog/engine/kernel/fatalerr.cpp", "prog/engine/kernel/kernelGlobalSetting.cpp",
              "prog/engine/kernel/globalVars/occlusion_map.cpp", "prog/engine/kernel/globalVars/hdrMode.cpp",
              "prog/engine/kernel/cdebug.c", "prog/engine/kernel/debugDumpStack.cpp",
              "prog/engine/kernel/logimpl.cpp", "prog/engine/kernel/writeStream.cpp",
              "prog/engine/kernel/cpuControl.cpp", "prog/engine/kernel/perfTimer.cpp")
    add_files("prog/engine/kernel/cpuFreq.cpp", "prog/engine/kernel/dagorHwExcept.cpp",
              "prog/engine/kernel/debug.cpp", "prog/engine/kernel/dagorMinidumpCallback.cpp")
    add_files("prog/engine/kernel/dagorHwBreakpoint.cpp") -- dev config, x64
    add_deps("minhook")
    add_includedirs("prog/3rdPartyLibs/minhook/Include")
target_end()

target("baseUtil")
    set_kind("static")
    dagor_base_includes()
    add_includedirs("prog/engine/sharedInclude")
    add_defines("__B_KERNEL_LIB")
    add_files("prog/engine/baseUtil/*.cpp")
target_end()

target("math")
    set_kind("static")
    dagor_base_includes()
    add_files("prog/engine/math/*.cpp") -- x86_64: dxtDecompressSimd.cpp comes with the glob
    remove_files("prog/engine/math/dxtDecompress.cpp", -- non-SIMD fallback only
                 "prog/engine/math/gaussTable.inc.cpp") -- #included by gaussTbl.cpp, not a jam source
    add_deps("eastl")
target_end()

target("dlmalloc")
    set_kind("static")
    dagor_base_includes()
    add_includedirs("prog/engine/sharedInclude")
    add_files("prog/3rdPartyLibs/memAllocators/dlmalloc/dlmalloc-2.8.4.c",
              "prog/3rdPartyLibs/memAllocators/dlmalloc/winapiMoreCore.cpp",
              "prog/3rdPartyLibs/memAllocators/dlmalloc/allocStep.cpp")
target_end()

-- engine/memory (Windows dev config: UseMemoryAllocator=def -> dlmalloc, debug level def)
target("memory")
    set_kind("static")
    dagor_base_includes()
    add_includedirs("prog/engine/sharedInclude", "prog/3rdPartyLibs/memAllocators")
    add_defines("__B_KERNEL_LIB", "USE_DLMALLOC")
    add_files("prog/engine/memory/dagmem.cpp", "prog/engine/memory/mspaceAlloc.cpp",
              "prog/engine/memory/framemem.cpp", "prog/engine/memory/physMem.cpp",
              "prog/engine/memory/dagmem_start.c", "prog/engine/memory/daProfileMemStub.cpp")
    add_deps("dlmalloc")
target_end()

target("daProfiler")
    set_kind("static")
    dagor_base_includes()
    add_includedirs("prog/engine/perfMon/daProfiler", "prog/engine/sharedInclude")
    add_defines("__B_KERNEL_LIB")
    add_files("prog/engine/perfMon/daProfiler/daProfiler.cpp",
              "prog/engine/perfMon/daProfiler/daProfilerPlugins.cpp",
              "prog/engine/perfMon/daProfiler/daProfilePageAllocator.cpp",
              "prog/engine/perfMon/daProfiler/daProfilerOOL.cpp",
              "prog/engine/perfMon/daProfiler/daProfilerThreads.cpp",
              "prog/engine/perfMon/daProfiler/daProfilerVSDump.cpp",
              "prog/engine/perfMon/daProfiler/daProfilerMessageServer.cpp",
              "prog/engine/perfMon/daProfiler/daProfilerDefaultMessages.cpp",
              "prog/engine/perfMon/daProfiler/daProfilerDumpServer.cpp",
              "prog/engine/perfMon/daProfiler/daProfilerDescriptions.cpp",
              "prog/engine/perfMon/daProfiler/daProfilerDataDescriptions.cpp",
              "prog/engine/perfMon/daProfiler/daProfilerSampling.cpp",
              "prog/engine/perfMon/daProfiler/daProfilerDumpHier.cpp",
              "prog/engine/perfMon/daProfiler/daProfilerSaveDump.cpp",
              "prog/engine/perfMon/daProfiler/daProfilerPrepareDump.cpp",
              "prog/engine/perfMon/daProfiler/daProfilerPlatform.cpp",
              "prog/engine/perfMon/daProfiler/daProfilerPlatformGPU.cpp",
              "prog/engine/perfMon/daProfiler/daProfilerFileDump.cpp",
              "prog/engine/perfMon/daProfiler/daProfilerLogDump.cpp",
              "prog/engine/perfMon/daProfiler/daProfilerNetServer.cpp",
              "prog/engine/perfMon/daProfiler/daProfilerUserSettings.cpp",
              "prog/engine/perfMon/daProfiler/daProfilerUserSettingsDump.cpp",
              "prog/engine/perfMon/daProfiler/daProfilerSymbolsCache.cpp",
              "prog/engine/perfMon/daProfiler/stackUnwinder/unwindStackWin.cpp")
target_end()

target("gpuProfilerStub")
    set_kind("static")
    dagor_base_includes()
    add_includedirs("prog/engine/sharedInclude", "prog/engine/perfMon", "prog/engine/perfMon/daProfiler")
    add_files("prog/engine/perfMon/gpuProfilerStub/gpuProfilerStub.cpp")
target_end()

-- build date/time constants normally produced by the Jam buildStamp step
target("buildStamp")
    set_kind("static")
    add_files("prog/_jBuild/buildStamp.c")
target_end()

target("messageBox")
    set_kind("static")
    dagor_base_includes()
    add_includedirs("prog/engine/sharedInclude")
    add_defines("__B_KERNEL_LIB", "__B_NO_MEM_BASE_INCLUDE")
    add_files("prog/engine/osApiWrappers/messageBox/messageBox.cpp")
    add_syslinks("Comctl32")
target_end()

target("osApiWrappers")
    set_kind("static")
    dagor_base_includes()
    add_includedirs("prog/engine/sharedInclude")
    add_defines("__B_KERNEL_LIB")
    add_files("prog/engine/osApiWrappers/*.cpp")
    -- windows-x86_64 selection; the glob also picks up non-windows root files
    remove_files("prog/engine/osApiWrappers/fastStackCaptureStub.cpp",
                 "prog/engine/osApiWrappers/addressWaitStdCondVar.cpp",
                 "prog/engine/osApiWrappers/convertUTF.cpp")
    add_syslinks("Shell32", "Version")
    add_deps("messageBox")
target_end()

target("startup")
    set_kind("static")
    dagor_base_includes()
    add_includedirs("prog/engine/sharedInclude", "prog/3rdPartyLibs")
    add_files("prog/engine/startup/*.cpp")
    add_deps("eastl")
target_end()

---------------------------------------------------------- ENet plugin ------
if get_config("plugin_enet") then
    -- Vendored ENet 1.3.13. Keep this target out of the default build.
    target("enet")
        set_kind("static")
        set_languages("c17")
        add_includedirs("prog/3rdPartyLibs/enet/include")
        add_defines("_DAGOR_ENET_EXT=1")
        if not is_plat("windows") then
            add_defines("HAS_SOCKLEN_T", "HAS_POLL", "HAS_INET_NTOP",
                        "HAS_INET_PTON", "HAS_MSGHDR_FLAGS", "SOMAXCONN=128")
            add_cflags("-Wno-unused-parameter")
        end
        add_files("prog/3rdPartyLibs/enet/callbacks.c",
                  "prog/3rdPartyLibs/enet/compress.c",
                  "prog/3rdPartyLibs/enet/enet_dagor.c",
                  "prog/3rdPartyLibs/enet/host.c",
                  "prog/3rdPartyLibs/enet/list.c",
                  "prog/3rdPartyLibs/enet/packet.c",
                  "prog/3rdPartyLibs/enet/peer.c",
                  "prog/3rdPartyLibs/enet/protocol.c")
        if is_plat("windows") then
            add_files("prog/3rdPartyLibs/enet/win32.c")
            add_syslinks("winmm", "ws2_32")
        else
            add_files("prog/3rdPartyLibs/enet/unix.c")
        end
    target_end()
end

------------------------------------------------------- fleeb studio ------
-- Fleeb Studio standalone editor shell. Uses vendored ImGui (docking branch) and
-- raylib/rlgl only for the window/input/render backend; no daEditor3x libs.
target("dagor-studio")
    set_kind("binary")
    dagor_base_includes()
    add_includedirs("prog/3rdPartyLibs/imgui", "prog/tools/dagorStudio")
    add_defines("IMGUI_USER_CONFIG=\"imgui_user_config.h\"")
    add_defines("__B_NO_MEM_BASE_INCLUDE")
    add_files("prog/tools/dagorStudio/*.cpp", "prog/tools/dagorStudio/panels/*.cpp")
    if get_config("plugin_enet") then
        add_defines("FLEEB_PLUGIN_ENET_ENABLED=1")
        add_includedirs("prog/3rdPartyLibs/enet/include")
        add_files("prog/tools/dagorStudioPlugins/enet_plugin.cpp")
        add_deps("enet")
    end
    if get_config("plugin_steamaudio") then
        add_defines("FLEEB_PLUGIN_STEAMAUDIO_ENABLED=1")
        add_includedirs("prog/3rdPartyLibs/miniaudio")
        add_files("prog/tools/dagorStudioPlugins/steamaudio_plugin.cpp")

        -- Steam Audio is optional. Supply both paths only when the SDK is installed.
        local steam_audio_include = os.getenv("STEAMAUDIO_INCLUDE_DIR")
        local steam_audio_library = os.getenv("STEAMAUDIO_LIBRARY_DIR")
        local has_steam_audio_library = steam_audio_library and (
            os.isfile(path.join(steam_audio_library, "phonon.lib")) or
            os.isfile(path.join(steam_audio_library, "libphonon.a")) or
            os.isfile(path.join(steam_audio_library, "libphonon.dylib")) or
            os.isfile(path.join(steam_audio_library, "libphonon.so"))
        )
        if steam_audio_include and has_steam_audio_library and
            os.isfile(path.join(steam_audio_include, "phonon.h")) then
            add_defines("FLEEB_STEAMAUDIO_SDK_AVAILABLE=1")
            add_includedirs(steam_audio_include)
            add_linkdirs(steam_audio_library)
            add_links("phonon")
        end
    end

    if get_config("plugin_rive") then
        add_defines("FLEEB_PLUGIN_RIVE_ENABLED=1")
        add_files("prog/tools/dagorStudioPlugins/rive_plugin.cpp")

        -- Rive C++ is optional. No runtime is downloaded by the build.
        local rive_include = os.getenv("RIVE_CPP_INCLUDE_DIR")
        local vendored_rive_include = "prog/3rdPartyLibs/rive-cpp/include"
        if not rive_include and os.isfile(path.join(vendored_rive_include, "rive/file.hpp")) then
            rive_include = vendored_rive_include
        end

        if rive_include and os.isfile(path.join(rive_include, "rive/file.hpp")) then
            add_defines("FLEEB_RIVE_CPP_AVAILABLE=1")
            add_includedirs(rive_include)

            local rive_library = os.getenv("RIVE_CPP_LIBRARY")
            if rive_library and os.isfile(rive_library) then
                add_ldflags(rive_library, {force = true})
            end
        end
    end
    add_files("prog/3rdPartyLibs/imgui/imgui.cpp", "prog/3rdPartyLibs/imgui/imgui_draw.cpp",
              "prog/3rdPartyLibs/imgui/imgui_widgets.cpp", "prog/3rdPartyLibs/imgui/imgui_tables.cpp")
    add_packages("raylib")
target_end()

-------------------------------------------------------------- samples ------
if get_config("samples") then
    -- Vertical-slice scaffold. physTest links a much larger graph in Jam
    -- (prog/samples/physTest/jamfile-phys-test); the not-yet-ported libs are
    -- listed in BUILD_XMAKE.md. This target compiles physTest.cpp but cannot
    -- link until the remaining libs are ported.
    target("physTest")
        set_kind("binary")
        dagor_base_includes()
        add_includedirs("prog/tools/sharedInclude", "prog/gameLibs/publicInclude", "prog/samples/commonFramework")
        -- from jamfile-test-bullet + 3rdPartyLibs/phys/phys-bt.jam (PhysEngine=BULLET)
        add_defines("USE_BULLET_PHYSICS")
        add_includedirs("prog/3rdPartyLibs/phys/bullet-3/src")
        add_files("prog/samples/physTest/physTest.cpp")
        add_deps("kernel", "baseUtil", "math", "osApiWrappers", "startup")
    target_end()
end

------------------------------------------------------- editor launcher ----
-- Launch daEditor3x on a workspace. Defaults to the minimal workspace template.
task("editor")
    on_run(function ()
        import("core.base.option")
        local ws = option.get("workspace")
                     or path.join(os.projectdir(), "templates/minimal_workspace/application.blk")
        local arch = os.arch()
        local arch_name = (arch == "arm64" or arch == "aarch64") and "arm64" or "x86_64"
        local dir = os.host() == "windows" and ("windows-" .. arch_name)
                    or (os.host() == "macosx" and ("macOS-" .. arch_name) or ("linux-" .. arch_name))
        local exe = path.join(os.projectdir(), "tools/dagor_cdk", dir, "daEditor3x-dev")
        if os.host() == "windows" then
            exe = exe .. ".exe"
        end
        if not os.isfile(exe) then
            raise(format("daEditor3x not found: %s\nBuild it with the Jam reference build:\n  cd prog/tools && jam -s Root=../.. -f sceneTools/daEditorX/jamfile-editor", exe))
        end
        if os.host() == "windows" then
            os.execv(exe, {ws}, {detach = true})
        else
            os.execv(exe, {ws})
        end
    end)
    set_menu({
        usage = "xmake editor [-w application.blk]",
        description = "Launch daEditor3x on an editor workspace (default: Black Powder & Brass).",
        options = {
            {'w', "workspace", "kv", nil, "Path to the workspace application.blk to open."},
        }
    })
task_end()

----------------------------------------------------- tools data staging ----
-- Stage the git-tracked minimal tool defaults (prog/tools/commonData_base,
-- prog/tools/dargbox/data_base) into the gitignored tools/ tree. Overlay copy:
-- build-generated files (guiShaders*.shdump.bin) are never touched.
-- Tool/editor targets (added as they get ported) should add_deps("stage_tools_data").
target("stage_tools_data")
    set_kind("phony")
    set_default(false)
    on_build(function (target)
        local root = os.projectdir()
        local function overlay(src, dst)
            if not os.isdir(src) then return end
            os.mkdir(dst)
            os.cp(src .. "/*", dst)
        end
        overlay(path.join(root, "prog/tools/commonData_base"), path.join(root, "tools/dagor_cdk/commonData"))
        overlay(path.join(root, "prog/tools/dargbox/data_base"), path.join(root, "tools/dargbox"))
        -- Scintilla.dll / Lexilla.dll exist only as prebuilt DLLs (no source in
        -- repo); required only when blkEditor is enabled on Windows.
        if get_config("blkeditor") and is_plat("windows") then
            local staged = path.join(root, "tools/dagor_cdk/windows-x86_64")
            for _, dll in ipairs({"Scintilla.dll", "Lexilla.dll"}) do
                if not os.isfile(path.join(staged, dll)) then
                    print(format("WARNING: %s not found in %s - blkEditor will not run until staged (from tools-base.7z)", dll, staged))
                end
            end
        end
        print("staged tool defaults: commonData_base -> tools/dagor_cdk/commonData, dargbox/data_base -> tools/dargbox")
    end)
target_end()
