-- The copy a plugin's build makes after it is built, as into a Mod Organizer 2
-- mod, so the game runs the new DLL at its next start. The plugin keeps its
-- option for the folder and its list of what goes where, and its after_build
-- calls copy once it has written the build record, see sources.lua:
--
--     import("deploy", { rootdir = path.join(os.projectdir(), "lib", "hxefcore", "xmake") })
--     deploy.copy(dir, { { target:targetfile(), plugins }, { target:symbolfile(), plugins } })

-- Copies each { file, folder } of a_files into its folder, made when it is
-- not there. Each is written beside the old file and then renamed over it,
-- so a game that still has the old DLL loaded keeps reading an intact copy.
-- A file that is not there, such as a PDB a build made none of, is skipped.
-- Then says that it deployed to a_dir.
function copy(a_dir, a_files)
    for _, entry in ipairs(a_files) do
        local file, into = entry[1], entry[2]
        if file and os.isfile(file) then
            os.mkdir(into)
            local dest = path.join(into, path.filename(file))
            os.cp(file, dest .. ".new")
            os.mv(dest .. ".new", dest)
        end
    end
    cprint("${bright green}deployed${clear} to %s", a_dir)
end

-- The presets a plugin with presets ships, publish/MCM_Presets/*.ini, as
-- entries for copy, each into the MCM_Presets folder of a_config, the folder
-- the base ini is deployed to, see hxef/Presets.h. Empty for a plugin that
-- ships none:
--
--     table.join2(files, deploy.presets(config))
function presets(a_config)
    local files = {}
    for _, file in ipairs(os.files(path.join(os.projectdir(), "publish", "MCM_Presets", "*.ini"))) do
        table.insert(files, { file, path.join(a_config, "MCM_Presets") })
    end
    return files
end
