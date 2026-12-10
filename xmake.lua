-- Hxef Core is built by the plugin that includes it, on that plugin's
-- lib/commonlibf4, so 1 copy of CommonLibF4 is in the build:
--
--     includes("lib/commonlibf4")
--     includes("lib/hxefcore")
--     target("CSFT")
--         add_deps("hxefcore")
--
-- Only as a project of its own does it include its own lib/commonlibf4 and,
-- on a Linux host, contrib/linux-cross. Its pin of the fork must then be the
-- plugin's.
if os.scriptdir() == os.projectdir() then
    -- include subprojects
    includes("lib/commonlibf4")

    -- A Linux host builds the Windows library through the contrib/linux-cross
    -- submodule, which a Windows build never reads.
    if is_host("linux") then
        includes("contrib/linux-cross")
    end

    -- set project constants
    set_project("HxefCore")
    set_version("0.1.0")
    set_license("GPL-3.0")
    set_languages("c++23")
    set_warnings("allextra")

    -- add common rules
    add_rules("mode.debug", "mode.releasedbg")
    add_rules("plugin.vsxmake.autoupdate")
end

-- A setting is a REX::TIniSetting, see include/hxef/Settings.h, which
-- CommonLibF4 builds only when asked for.
set_config("commonlib_ini", true)

-- define targets
target("hxefcore")
    set_kind("static")

    -- Built when the plugin that includes it is, and by default only as a
    -- project of its own.
    set_default(os.scriptdir() == os.projectdir())

    add_deps("commonlibf4")

    -- The public headers are written from include, #include "hxef/Settings.h".
    -- Every other file is under src, with its includes written from src, such
    -- as #include "Patch/Ledger.h".
    add_files("src/**.cpp")
    add_headerfiles("include/(hxef/**.h)")
    add_headerfiles("src/**.h", { install = false })
    add_includedirs("include", { public = true })
    add_includedirs("src")
    set_pcxxheader("src/pch.h")

    -- The sources are UTF-8, and so is the English compiled in from
    -- lang/en.ini. Without this MSVC reads them in the machine's code page and
    -- any letter past ASCII comes out wrong.
    add_cxflags("/utf-8", { tools = { "cl", "clang_cl" } })

    -- The library's own keys, hxef/CoreKeys.h, are written into the generated
    -- folder from lang/en.ini first, see xmake/texts.lua. The plugin's keys
    -- are its own build's.
    on_config(function (target)
        target:add("includedirs", target:autogendir())
    end)
    before_build(function (target)
        import("texts", { rootdir = path.join(target:scriptdir(), "xmake") })
        texts.build(target:autogendir(), {
            folder = path.join(target:scriptdir(), "lang"),
            header = "hxef/CoreKeys.h",
            namespace = "hxef::Text",
            table = "kCore",
            prefix = "CORE_",
            sources = path.join(target:scriptdir(), "src"),
            owner = "Hxef Core",
        })
        -- The Preset rows' keys, hxef/PresetKeys.h, from lang/presets/en.ini.
        -- A plugin with presets joins those files too, see texts.join.
        texts.build(target:autogendir(), {
            folder = path.join(target:scriptdir(), "lang", "presets"),
            header = "hxef/PresetKeys.h",
            namespace = "hxef::Text",
            table = "kPresets",
            prefix = "PRESETS_",
            sources = path.join(target:scriptdir(), "src"),
            owner = "Hxef Core",
        })
    end)
target_end()
