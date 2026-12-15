-- The steps of a plugin's xmake release task that every plugin of hxef
-- shares: the Nexus Mods texts checked, the language files checked, the last
-- build found and judged current, and the archive packed. The plugin keeps its
-- task with its options, what goes into which folder of the archive, and the
-- archive's name. Its on_run calls them in this order:
--
--     import("release", { rootdir = path.join(os.projectdir(), "lib", "hxefcore", "xmake") })
--     local description, changelog = release.nexus(version)     -- with --nexus
--     release.texts({ owner = "CSFT.dll" })                   -- presets = true with presets
--     local dll, pdb = release.last_build(target, recorded, option.get("lastbuild"))
--     local stage = release.stage()
--     ... the plugin's files copied into stage ...
--     release.presets(config)                                   -- with presets
--     release.pack(file, stage, { "F4SE", "MCM" })
--     release.print_nexus(description, changelog)               -- with --nexus
--
-- It never builds: a build run from inside a task fails, since the task has
-- loaded the project already.

-- The lines under the line that holds only a_version, up to the next version
-- line, without the blank lines around them.
local function block(a_file, a_version)
    local lines = {}
    local inside = false
    for line in (io.readfile(a_file) .. "\n"):gmatch("(.-)\r?\n") do
        if line:match("^%d+%.%d+%.%d+$") then
            if inside then
                break
            end
            inside = line == a_version
        elseif inside then
            table.insert(lines, line)
        end
    end
    return (table.concat(lines, "\n"):gsub("^%s+", ""):gsub("%s+$", ""))
end

-- This version's file description and changelog, from file_descriptions.txt
-- and changelog.txt in publish/nexusmods, checked first, so a text to fix
-- stops the release early. Nexus Mods takes at most 255 characters for a
-- file's description, and every text here is plain ASCII, 1 byte each. The
-- description runs from "v<version>" to "OG/AE only" after a blank line, the
-- newlines counted.
function nexus(a_version)
    local texts = path.join(os.projectdir(), "publish", "nexusmods")
    local description = block(path.join(texts, "file_descriptions.txt"), a_version)
    local changelog = block(path.join(texts, "changelog.txt"), a_version)
    if description:sub(1, #("v" .. a_version)) ~= "v" .. a_version then
        raise("publish/nexusmods/file_descriptions.txt needs a %s block that starts \"v%s\"", a_version, a_version)
    end
    if description:sub(-#"\n\nOG/AE only") ~= "\n\nOG/AE only" then
        raise("the %s file description ends in a blank line and \"OG/AE only\"", a_version)
    end
    if #description > 255 then
        raise("the %s file description is %d characters, and Nexus Mods takes 255", a_version, #description)
    end
    if changelog == "" then
        raise("publish/nexusmods/changelog.txt needs a %s block", a_version)
    end
    return description, changelog
end

-- Stops on any fault of a language file, the plugin's in publish/Translations,
-- then the library's, and for a plugin with presets, a_conf.presets true, the
-- library's lines of the Preset rows, which a plain build only warns about.
-- a_conf.owner names the plugin's DLL, <name>.dll, a_conf.check is its own
-- check when it has one, see texts.lua. With presets the plugin's lines the
-- library finds by name are checked as a build checks them, against the
-- presets the plugin ships in publish/MCM_Presets, each file named <name>_.
function texts(a_conf)
    local lines = import("texts", { rootdir = os.scriptdir(), anonymous = true })
    local library = path.directory(os.scriptdir())
    lines.check({
        folder = path.join(os.projectdir(), "publish", "Translations"),
        sources = path.join(os.projectdir(), "src"),
        owner = a_conf.owner,
        check = a_conf.check,
        presets = a_conf.presets and {
            prefix = path.basename(a_conf.owner) .. "_",
            folder = path.join(os.projectdir(), "publish", "MCM_Presets"),
        } or nil,
    })
    lines.check({
        folder = path.join(library, "lang"),
        sources = path.join(library, "src"),
        owner = "Hxef Core",
    })
    if a_conf.presets then
        lines.check({
            folder = path.join(library, "lang", "presets"),
            sources = path.join(library, "src"),
            owner = "Hxef Core",
        })
    end
end

-- The DLL and PDB a_target's last build made, found by path in the target's
-- folder, since the rule that makes a plugin a DLL sets its kind only when a
-- build configures it. Stops when they are missing, or when a file the DLL is
-- made from differs from the one the build read, naming each such file, unless
-- a_lastbuild, for a change that never reaches the DLL. a_recorded names the
-- files as the build record does, see sources.lua. A DLL with no record of its
-- own is judged by file times. Says which build it packs.
function last_build(a_target, a_recorded, a_lastbuild)
    local sources = import("sources", { rootdir = os.scriptdir(), anonymous = true })
    local name = a_target:name()
    local dll = path.join(a_target:targetdir(), a_target:basename() .. ".dll")
    local pdb = path.join(a_target:targetdir(), a_target:basename() .. ".pdb")
    if not os.isfile(dll) or not os.isfile(pdb) then
        raise("%s and its PDB are missing, run xmake to build %s first", path.relative(dll, os.projectdir()), name)
    end

    -- What changed since the last build, or nil when nothing did.
    local built = sources.compare(dll, a_recorded)
    local stale
    if built and #built.differ > 0 then
        local shown = table.slice(built.differ, 1, 10)
        local more = #built.differ - #shown
        stale = string.format("the sources differ from the last build's at %s: %s%s", built.commit, table.concat(shown, ", "),
            more > 0 and string.format(" and %d more", more) or "")
    elseif not built then
        local newer = sources.newer(math.min(os.mtime(dll), os.mtime(pdb)), a_recorded)
        if newer then
            stale = newer .. " is newer than the last build, which has no record of its sources"
        end
    end
    if stale and not a_lastbuild then
        raise("%s. Run xmake to build %s first, or pass --lastbuild when the change never reaches the DLL", stale, name)
    end
    if stale then
        cprint("packing the DLL and PDB of the last build, although %s", stale)
    elseif built then
        cprint("packing the DLL and PDB of the last build at %s, since every source is as it was built", built.commit)
    else
        cprint("packing the DLL and PDB of the last build, since no source changed after it")
    end
    return dll, pdb
end

-- A fresh temporary folder to stage the archive's files in, so nothing under
-- build changes but the zip.
function stage()
    return os.tmpfile() .. ".dir"
end

-- Copies the presets a plugin with presets ships, publish/MCM_Presets/*.ini,
-- into the MCM_Presets folder of a_config, the folder of the base ini in the
-- stage, see hxef/Presets.h. Nothing for a plugin that ships none.
function presets(a_config)
    local files = os.files(path.join(os.projectdir(), "publish", "MCM_Presets", "*.ini"))
    if #files == 0 then
        return
    end
    local into = path.join(a_config, "MCM_Presets")
    os.mkdir(into)
    for _, file in ipairs(files) do
        os.cp(file, into)
    end
end

-- Packs the folders a_packed of a_stage into a_file, an absolute path,
-- replacing an older one. A zip stores each file's time twice, once in local
-- time and once in UTC, so the gap between the 2 gives away the packer's time
-- zone. On Linux, TZ set to UTC makes both the same.
function pack(a_file, a_stage, a_packed)
    local archive = import("utils.archive", { anonymous = true })
    os.mkdir(path.directory(a_file))
    os.tryrm(a_file)
    os.setenv("TZ", "UTC")
    archive.archive(a_file, a_packed, { curdir = a_stage })
    cprint("${bright green}packed${clear} %s", a_file)
end

-- Prints this version's texts, ready to paste into the upload form.
function print_nexus(a_description, a_changelog)
    cprint("${bright}File description${clear}, %d of 255 characters:\n%s\n", #a_description, a_description)
    cprint("${bright}Changelog${clear}:\n%s", a_changelog)
end
