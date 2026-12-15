-- A folder of language files, for the build and the release: a plugin's
-- publish/Translations, or Hxef Core's own lang.
--
-- en.ini is the 1 source of English. Every build writes the header a_conf
-- names from it, 1 key per line and the English the DLL falls back to, and
-- fails on a broken en.ini. The other files are checked against it: a build
-- warns about each fault, so it passes while a new line waits for its
-- translations, and xmake release stops on any. The plugin ships neither
-- folder as it is: join writes 1 file per language holding the plugin's lines
-- and the library's, and src/Text/Translations.cpp reads that file in the
-- game by the same rules, line by line. join_config and join_ini at the end
-- write the library's own rows of the MCM page and lines of the ini into the
-- config.json and the ini a plugin ships, where its files mark them, and
-- join_all runs the 3 joins for a plugin with the usual folders.
--
-- a_conf, as both xmake.lua files hand it:
--   folder     the folder of en.ini, absolute
--   header     the header written into the build folder, "Text/Keys.h"
--   namespace  the namespace the header's keys are in, "Text"
--   table      the hxef::Text::Table its keys name, "kPlugin" or "kCore"
--   prefix     put before KEY_COUNT and ENGLISH, "" or "CORE_"
--   sources    the src folder, absolute, searched for keys no file names
--   owner      what the English is compiled into, "CSFT.dll"
--   check      optional, the plugin's own check of its English, run after the
--              library's, see unused
--   presets    optional, for a plugin with Options::presets: { prefix =
--              "CSFT_", folder = its publish/MCM_Presets, absolute }, so the
--              lines the library finds by name count as used and each
--              shipped preset's description is checked, see presets_unused.
--              With whole = the plugin's ini, and unheld = what no preset
--              holds, each shipped preset is also warned of for a key it
--              does not set, see presets_missing

-- The 2 numbers [Layout] may set, and their bounds. Fit.cpp's own note says
-- why a grey row stops at 20 lines.
local LAYOUT = {
    linewidth = { name = "LineWidth", low = 10, high = 100 },
    rowlines = { name = "RowLines", low = 5, high = 20 },
}

-- Ends each English text in the header, so no text may hold it.
local RAW_END = ")hxef\""

local function trimmed(a_text)
    return (a_text:gsub("^[ \t]+", ""):gsub("[ \t]+$", ""))
end

-- a_folder as the messages name it, from the project's root.
local function shown(a_folder)
    return path.unix(path.relative(a_folder, os.projectdir()))
end

-- The line of a_text that holds byte a_at.
local function line_at(a_text, a_at)
    local _, breaks = a_text:sub(1, a_at):gsub("\n", "")
    return breaks + 1
end

-- The byte where a_text stops being UTF-8, or nil when all of it is.
local function bad_utf8(a_text)
    local i = 1
    while i <= #a_text do
        local byte = a_text:byte(i)
        local size = byte < 0x80 and 1 or byte >= 0xC2 and byte <= 0xDF and 2 or byte >= 0xE0 and byte <= 0xEF and 3 or byte >= 0xF0 and byte <= 0xF4 and 4
        if not size then
            return i
        end
        for k = 1, size - 1 do
            local trail = a_text:byte(i + k)
            if not trail or trail < 0x80 or trail > 0xBF then
                return i
            end
        end
        -- No overlong forms, no UTF-16 halves, nothing past U+10FFFF.
        local second = a_text:byte(i + 1)
        if (byte == 0xE0 and second < 0xA0) or (byte == 0xED and second > 0x9F) or
            (byte == 0xF0 and second < 0x90) or (byte == 0xF4 and second > 0x8F) then
            return i
        end
        i = i + size
    end
end

-- The {n} slots of a_text as a set, or nil and why not. Only a bare {n}
-- counts, or {{ and }} for a brace, so std::vformat can always format it.
local function slots(a_text)
    local set = {}
    local i = 1
    while i <= #a_text do
        local char = a_text:sub(i, i)
        if char == "{" and a_text:sub(i + 1, i + 1) == "{" then
            i = i + 2
        elseif char == "{" then
            local number = a_text:match("^{(%d+)}", i)
            if number and (number == "0" or not number:find("^0")) then
                set[number] = true
                i = i + #number + 2
            else
                local spec = a_text:match("^{(%d+):[^}]*}", i)
                if spec then
                    return nil, string.format("holds %s, and only a bare {%s} works", a_text:match("^{%d+:[^}]*}", i), spec)
                end
                return nil, "holds a { that is no {0}, {1} or {2}"
            end
        elseif char == "}" and a_text:sub(i + 1, i + 1) == "}" then
            i = i + 2
        elseif char == "}" then
            return nil, "holds a } that closes no {0}, {1} or {2}"
        else
            i = i + 1
        end
    end
    return set
end

-- Why a_set differs from a_english, or nil when they hold the same slots.
local function slots_differ(a_set, a_english)
    for number in pairs(a_english) do
        if not a_set[number] then
            return string.format("lacks {%s}, which the English line has", number)
        end
    end
    for number in pairs(a_set) do
        if not a_english[number] then
            return string.format("holds {%s}, which the English line lacks", number)
        end
    end
end

-- A file as its KEY=text lines and its faults, each naming its line. A
-- [Layout] number is checked here and kept nowhere, since only the game reads
-- it.
local function parse(a_file, a_folder)
    local name = shown(a_folder) .. "/" .. path.filename(a_file)
    local text = io.readfile(a_file, { encoding = "binary" })
    local file = { name = name, lines = {}, faults = {}, refused = false }
    local function fault(a_number, a_why)
        table.insert(file.faults, a_number and string.format("%s line %d: %s", name, a_number, a_why) or string.format("%s %s", name, a_why))
    end
    if text:sub(1, 3) == "\239\187\191" or text:sub(1, 2) == "\255\254" or text:sub(1, 2) == "\254\255" then
        fault(nil, "starts with a byte order mark, and a shipped file is UTF-8 without one")
        file.refused = true
        return file
    end
    local bad = bad_utf8(text)
    if bad then
        fault(line_at(text, bad), "is no UTF-8")
        file.refused = true
        return file
    end
    local section = ""
    local number = 0
    for line in (text .. "\n"):gmatch("(.-)\r?\n") do
        number = number + 1
        line = trimmed(line)
        if line == "" or line:find("^[;#]") then
            -- A comment or a blank line.
        elseif line:find("^%[") then
            local heading = line:match("^%[([^%]]*)%]")
            if heading then
                section = trimmed(heading):lower()
            else
                fault(number, "is no KEY=text, [section] or ; comment")
            end
        else
            local key, value = line:match("^([^=]+)=(.*)$")
            if not key then
                fault(number, "is no KEY=text, [section] or ; comment")
            else
                key, value = trimmed(key), trimmed(value)
                local layout = section == "layout" and LAYOUT[key:lower()]
                if layout then
                    local count = tonumber(value:match("^%d+$") or "")
                    if not count or count < layout.low or count > layout.high then
                        fault(number, string.format("%s %s is no whole number from %d to %d", layout.name, value, layout.low, layout.high))
                    end
                else
                    table.insert(file.lines, { key = key, text = value, number = number })
                end
            end
        end
    end
    return file
end

-- A fault of a_line in a_file, naming its line and key.
local function line_fault(a_file, a_line, a_why)
    return string.format("%s line %d: %s %s", a_file.name, a_line.number, a_line.key, a_why)
end

-- The faults every file's lines share, a key given twice or no text, or nil.
-- Notes the first line of each key in a_seen.
local function shared_fault(a_line, a_seen)
    local before = a_seen[a_line.key]
    a_seen[a_line.key] = before or a_line.number
    if before then
        return string.format("comes again after line %d", before)
    elseif a_line.text == "" then
        return "has no text"
    end
end

-- en.ini as the list of its lines, each with its slots. Raises on anything
-- that would make a broken header or an English line the game cannot show.
local function english(a_conf)
    local file = parse(path.join(a_conf.folder, "en.ini"), a_conf.folder)
    local seen = {}
    for _, line in ipairs(file.lines) do
        line.slots = {}
        local why
        if not line.key:match("^[A-Z][A-Z0-9_]*$") then
            why = "is no key, which is A to Z, 0 to 9 and _, starting with a letter"
        else
            why = shared_fault(line, seen)
        end
        if not why and line.text:find(RAW_END, 1, true) then
            why = "holds " .. RAW_END .. ", which ends a text in the header"
        end
        if not why then
            local set
            set, why = slots(line.text)
            line.slots = set or line.slots
        end
        if why then
            table.insert(file.faults, line_fault(file, line, why))
        end
    end
    if #file.lines == 0 then
        table.insert(file.faults, file.name .. " has no lines")
    end
    if #file.faults > 0 then
        raise("en.ini is the English compiled into %s, so the build stops:\n  %s", a_conf.owner, table.concat(file.faults, "\n  "))
    end
    return file.lines
end

-- Every fault of the files beside en.ini, each against the English.
local function faults(a_folder, a_english)
    local out = {}
    local index = {}
    for _, line in ipairs(a_english) do
        index[line.key] = line
    end
    for _, file_path in ipairs(os.files(path.join(a_folder, "*.ini"))) do
        if path.filename(file_path) ~= "en.ini" then
            local file = parse(file_path, a_folder)
            table.join2(out, file.faults)
            local seen = {}
            for _, line in ipairs(file.lines) do
                local own = index[line.key]
                local why
                if not own then
                    why = "is no key of en.ini"
                else
                    why = shared_fault(line, seen)
                end
                if not why then
                    local set
                    set, why = slots(line.text)
                    why = why or slots_differ(set, own.slots)
                end
                if why then
                    table.insert(out, line_fault(file, line, why))
                end
            end
            for _, line in ipairs(a_english) do
                if not seen[line.key] and not file.refused then
                    table.insert(out, string.format("%s lacks %s, line %d of en.ini", file.name, line.key, line.number))
                end
            end
        end
    end
    return out
end

-- The sDescription under [Presets] of a preset's file, or nil.
local function description(a_file)
    local section = ""
    for line in (io.readfile(a_file, { encoding = "binary" }) .. "\n"):gmatch("(.-)\r?\n") do
        line = trimmed(line)
        local heading = line:match("^%[([^%]]*)%]")
        if heading then
            section = trimmed(heading):lower()
        elseif section == "presets" then
            local key, value = line:match("^([^=;#]+)=(.*)$")
            if key and trimmed(key):lower() == "sdescription" then
                return trimmed(value)
            end
        end
    end
    return nil
end

-- The keys of an ini file, "section.key" in lower case = as the file spells
-- it, "Saving.iSaveHealth". An @hxef line counts as the key it names.
local function ini_keys(a_file)
    local keys, section = {}, ""
    for line in (io.readfile(a_file, { encoding = "binary" }) .. "\n"):gmatch("(.-)\r?\n") do
        line = trimmed(line)
        local heading = line:match("^%[([^%]]*)%]")
        local key = line:match("^([^=;#@]+)=") or line:match("^@hxef%s+(%S+)$")
        if heading then
            section = trimmed(heading)
        elseif key then
            local name = section .. "." .. trimmed(key)
            keys[name:lower()] = name
        end
    end
    return keys
end

-- For a plugin whose shipped presets each set every setting a preset holds,
-- a_presets.whole names its ini: the keys of it that a_file does not set,
-- each as a warning, since such a key plays the ini's value under that
-- preset. [Log] and [Presets] are never held, and a_presets.unheld names
-- what else is not, whole sections and single keys, { "Menu", "Main.bOn" }:
-- the sections of the plugin's Options::presetsNotHeldSections, the keys of
-- its presetsNotHeld, and its master switch and lock switch, which are in
-- neither list. Nothing reads the plugin's code for them, so the 2 are kept
-- in step by hand.
local function presets_missing(a_file, a_presets)
    local unheld = { log = true, presets = true }
    for _, name in ipairs(a_presets.unheld or {}) do
        unheld[name:lower()] = true
    end
    local has = ini_keys(a_file)
    local missing = {}
    for key, name in pairs(ini_keys(a_presets.whole)) do
        if not has[key] and not unheld[key] and not unheld[key:match("^[^.]*")] then
            table.insert(missing, name)
        end
    end
    table.sort(missing)
    local out = {}
    for _, key in ipairs(missing) do
        table.insert(out, string.format("%s does not set %s, so the value of %s plays under it", shown(a_file), key, shown(a_presets.whole)))
    end
    return out
end

-- For a plugin with presets: the keys of a_english the library finds by
-- name, PRESET_HELP, PRESET_ABOUT_DEFAULT and the PRESET_ABOUT_ line of each
-- shipped preset by its file name without the prefix,
-- PRESET_ABOUT_SUPPLY_LINES for CSFT_Supply_Lines.ini, which shows
-- translated only while the file's sDescription is that line's English.
-- With a_conf.presets.whole each file is also read by presets_missing.
-- Gives back the warnings and the keys it accounts for, key = true. Each
-- warning lets the build and the release go on.
local function presets_unused(a_english, a_conf)
    local presets = a_conf.presets
    local folder = shown(a_conf.folder)
    local known = { PRESET_HELP = true, PRESET_ABOUT_DEFAULT = true }
    local lines = {}
    for _, line in ipairs(a_english) do
        lines[line.key] = line
    end
    local out = {}
    for _, key in ipairs({ "PRESET_HELP", "PRESET_ABOUT_DEFAULT" }) do
        if not lines[key] then
            table.insert(out, string.format("%s/en.ini has no line %s, which the Preset rows show", folder, key))
        end
    end
    local files = os.files(path.join(presets.folder, "*.ini"))
    table.sort(files)
    for _, file in ipairs(files) do
        local stem = path.basename(file)
        if stem:sub(1, #presets.prefix) == presets.prefix and #stem > #presets.prefix then
            stem = stem:sub(#presets.prefix + 1)
        end
        local key = "PRESET_ABOUT_" .. stem:upper()
        local name = shown(file)
        known[key] = true
        local line = lines[key]
        if not line then
            table.insert(out, string.format("%s has no line %s in %s/en.ini, so its description shows untranslated", name, key, folder))
        elseif description(file) ~= line.text then
            table.insert(out, string.format("%s's sDescription is not the English of %s, line %d of %s/en.ini, so it shows untranslated", name,
                key, line.number, folder))
        end
        if presets.whole then
            table.join2(out, presets_missing(file, presets))
        end
    end
    for _, line in ipairs(a_english) do
        if line.key:find("^PRESET_ABOUT_") and not known[line.key] then
            table.insert(out, string.format("%s/en.ini line %d: %s is the line of no preset in %s", folder, line.number, line.key, shown(presets.folder)))
            known[line.key] = true
        end
    end
    return out, known
end

-- The keys of en.ini that no file under a_conf.sources names, so a line
-- nobody shows, then the faults of the plugin's own check. a_conf.check, when
-- the plugin gives one, is handed the lines of en.ini, each { key, text,
-- number }, and those of them no file names. It gives back a list of its own
-- faults and a table of the keys it accounts for, key = true, such as a line
-- found by a file name of the plugin's, which then get no fault here. A
-- plugin with presets has the lines presets_unused accounts for checked
-- there first.
local function unused(a_english, a_conf)
    local words = {}
    for _, file in ipairs(os.files(path.join(a_conf.sources, "**"))) do
        for word in io.readfile(file):gmatch("[%w_]+") do
            words[word] = true
        end
    end
    local unnamed = {}
    for _, line in ipairs(a_english) do
        if not words[line.key] then
            table.insert(unnamed, line)
        end
    end
    local own = {}
    local known = {}
    if a_conf.check then
        own, known = a_conf.check(a_english, unnamed)
        own = own or {}
        known = known or {}
    end
    if a_conf.presets then
        local warned, found = presets_unused(a_english, a_conf)
        table.join2(own, warned)
        for key in pairs(found) do
            known[key] = true
        end
    end
    local out = {}
    for _, line in ipairs(unnamed) do
        if not known[line.key] then
            table.insert(out, string.format("%s/en.ini line %d: %s is named by no file under %s", shown(a_conf.folder), line.number, line.key,
                shown(a_conf.sources)))
        end
    end
    for _, why in ipairs(own) do
        table.insert(out, why)
    end
    return out
end

-- Every warning is printed, where wprint shows only the first without -v.
local function warn(a_why)
    cprint("${color.warning}warning:${clear} %s", a_why)
end

-- The header for a_english, the text only. Each key's comment is its English.
local function keys_header(a_english, a_conf)
    local count = a_conf.prefix .. "KEY_COUNT"
    local out = {
        "#pragma once",
        "",
        string.format("// Written by Hxef Core's xmake/texts.lua from %s/en.ini. Edit en.ini,", shown(a_conf.folder)),
        "// never this file.",
        "",
        "#include \"hxef/Text.h\"",
        "",
        "#include <cstddef>",
        "",
        "namespace " .. a_conf.namespace,
        "{",
        string.format("\tinline constexpr std::size_t %s = %d;", count, #a_english),
    }
    for i, line in ipairs(a_english) do
        table.insert(out, "")
        -- A backslash at the end of a // comment would swallow the next line.
        table.insert(out, "\t// " .. (line.text:find("\\$") and line.text .. " (ends in a backslash)" or line.text))
        table.insert(out, string.format("\tinline constexpr hxef::Text::Key %s{ %d, hxef::Text::Table::%s };", line.key, i - 1, a_conf.table))
    end
    table.insert(out, "")
    table.insert(out, string.format("\tinline constexpr hxef::Text::EnglishLine %sENGLISH[%s]{", a_conf.prefix, count))
    for _, line in ipairs(a_english) do
        table.insert(out, string.format("\t\t{ \"%s\", R\"hxef(%s%s },", line.key, line.text, RAW_END))
    end
    table.insert(out, "\t};")
    table.insert(out, "}")
    return table.concat(out, "\n") .. "\n"
end

-- What every build runs first: a_conf.header written into a_dir when en.ini
-- changed it, and a warning for each fault of the other files.
function build(a_dir, a_conf)
    local lines = english(a_conf)
    local file = path.join(a_dir, a_conf.header)
    local text = keys_header(lines, a_conf)
    -- Written only when it changes, so a build with no new text recompiles
    -- nothing.
    if not os.isfile(file) or io.readfile(file, { encoding = "binary" }) ~= text then
        io.writefile(file, text, { encoding = "binary" })
    end
    for _, why in ipairs(faults(a_conf.folder, lines)) do
        warn(why)
    end
    for _, why in ipairs(unused(lines, a_conf)) do
        warn(why)
    end
end

-- What xmake release runs first: it stops on any fault of a shipped file.
-- a_conf needs only folder, sources and owner, check when the plugin has one,
-- and presets for a plugin with presets, as build takes it.
function check(a_conf)
    local lines = english(a_conf)
    local found = faults(a_conf.folder, lines)
    if #found > 0 then
        raise("the language files need fixing before a release:\n  %s", table.concat(found, "\n  "))
    end
    for _, why in ipairs(unused(lines, a_conf)) do
        warn(why)
    end
end

-- a_text without its header, the comments and blank lines before its first
-- [section] or key, and with a_break ending every line.
local function body(a_text, a_break)
    local out = {}
    local started = false
    for line in (a_text .. "\n"):gmatch("(.-)\r?\n") do
        started = started or not (trimmed(line) == "" or trimmed(line):find("^[;#]"))
        if started then
            table.insert(out, line)
        end
    end
    while #out > 0 and trimmed(out[#out]) == "" do
        table.remove(out)
    end
    return table.concat(out, a_break) .. a_break
end

-- The language files a plugin ships, 1 per file of a_conf.folder, written
-- into a_dir: the plugin's file as it is, then the library's lines of the
-- same code without the library's header, then for a plugin with presets
-- the library's lines of the Preset rows the same way, so a player finds 1
-- file per language. A code only the library has ships nothing, and a code
-- the library lacks ships the plugin's lines alone. Stops when 2 en.ini files
-- have a key, since the game takes such a key for the plugin's only. Returns
-- the files written.
-- a_conf:
--   folder   the plugin's folder of en.ini, absolute
--   library  Hxef Core's lang folder, absolute
--   presets  optional, true for a plugin with Options::presets, so
--            library/presets is joined too
function join(a_dir, a_conf)
    local libraries = { a_conf.library }
    if a_conf.presets then
        table.insert(libraries, path.join(a_conf.library, "presets"))
    end
    local own = {}
    for _, line in ipairs(parse(path.join(a_conf.folder, "en.ini"), a_conf.folder).lines) do
        own[line.key] = true
    end
    for _, library in ipairs(libraries) do
        local shared = {}
        for _, line in ipairs(parse(path.join(library, "en.ini"), library).lines) do
            if own[line.key] then
                table.insert(shared, line.key)
            end
        end
        if #shared > 0 then
            raise("%s/en.ini and %s/en.ini both have %s, and a key may be in only 1 of them", shown(a_conf.folder), shown(library),
                table.concat(shared, ", "))
        end
    end

    os.mkdir(a_dir)
    local written = {}
    for _, file in ipairs(os.files(path.join(a_conf.folder, "*.ini"))) do
        local name = path.filename(file)
        local text = io.readfile(file, { encoding = "binary" })
        for _, folder in ipairs(libraries) do
            local library = path.join(folder, name)
            if os.isfile(library) then
                -- The library's lines take the plugin file's line ends.
                local line_break = text:find("\r\n", 1, true) and "\r\n" or "\n"
                text = text:gsub("[\r\n]+$", "") .. line_break .. line_break .. body(io.readfile(library, { encoding = "binary" }), line_break)
            end
        end
        -- Written only when it changes, so the deploy copies the same bytes.
        local dest = path.join(a_dir, name)
        if not os.isfile(dest) or io.readfile(dest, { encoding = "binary" }) ~= text then
            io.writefile(dest, text, { encoding = "binary" })
        end
        table.insert(written, dest)
    end
    return written
end

-- -------------------------------------------------------------------
-- The library's own rows of the MCM page and lines of the ini
-- -------------------------------------------------------------------

-- The rows of a plugin's main page that the library answers, by the name a
-- marker gives them. {name} is the plugin's short name, config.json's
-- modName, and {plugin} the name F4SE knows it by. The numbers after the
-- marker's name fill {1} and {2}: the note's group, the list files line's
-- group, and the lock's groups while unlocked and while locked. A row's
-- second line onward is indented 2 more than the marker.
local ROWS = {
    version = {
        '{ "type": "text", "text": "{name}|version", "textFromFormName": true }',
    },
    note = {
        '{ "id": "parts:Note", "type": "hiddenSwitcher", "groupControl": {1},',
        '  "valueOptions": { "sourceType": "ModSettingBool" } },',
        '{ "type": "text", "html": true, "noTint": true, "groupCondition": {1},',
        '  "text": "{name}|parts.note", "textFromFormName": true,',
        '  "help": "{name}|parts.help", "helpFromFormName": true }',
    },
    -- The line that counts the list files, shown by its hidden switch while
    -- their last reads took a line or left one out, see
    -- Options::listFolders in include/hxef/Plugin.h.
    lists = {
        '{ "id": "lists:Any", "type": "hiddenSwitcher", "groupControl": {1},',
        '  "valueOptions": { "sourceType": "ModSettingBool" } },',
        '{ "type": "text", "html": true, "noTint": true, "groupCondition": {1},',
        '  "text": "{name}|lists.line", "textFromFormName": true }',
    },
    lockswitches = {
        '{ "id": "LockSettings:Open", "type": "hiddenSwitcher", "groupControl": {1},',
        '  "valueOptions": { "sourceType": "ModSettingBool" } },',
        '{ "id": "LockSettings:Shut", "type": "hiddenSwitcher", "groupControl": {2},',
        '  "valueOptions": { "sourceType": "ModSettingBool" } }',
    },
    lock = {
        '{ "type": "button", "groupCondition": {1},',
        '  "text": "{name}|LockSettings", "textFromFormName": true,',
        '  "help": "{name}|LockSettings.help", "helpFromFormName": true,',
        '  "action": { "type": "CallExternalFunction", "plugin": "{plugin}", "function": "LockSettings", "params": [] } },',
        '{ "type": "text", "html": true, "noTint": true, "groupCondition": {2},',
        '  "text": "{name}|LockSettings.line", "textFromFormName": true }',
    },
    log = {
        '{ "type": "section", "text": "{name}|Log", "textFromFormName": true },',
        '{ "id": "iLogLevel:Log", "type": "stepper",',
        '  "text": "{name}|sLogLevel", "textFromFormName": true,',
        '  "help": "{name}|sLogLevel.help", "helpFromFormName": true,',
        '  "valueOptions": { "options": ["trace", "debug", "info", "warning", "error"], "sourceType": "ModSettingInt" } },',
        '{ "id": "iLogFiles:Log", "type": "slider",',
        '  "text": "{name}|iLogFiles", "textFromFormName": true,',
        '  "help": "{name}|iLogFiles.help", "helpFromFormName": true,',
        '  "valueOptions": { "min": 1, "max": 10, "step": 1, "sourceType": "ModSettingInt" } }',
    },
    -- The Preset rows, for a plugin with Options::presets, see
    -- presets_fills for {shown}, {changes}, {own} and {about}.
    presets = {
        '{ "type": "section", "text": "{name}|Presets", "textFromFormName": true{shown} },',
        '{ "id": "iPreset:Presets", "type": "dropdown"{shown}, "refreshMenu": true,',
        '  "text": "{name}|iPreset", "textFromFormName": true,',
        '  "help": "{name}|iPreset.help", "helpFromFormName": true,',
        '  "valueOptions": { "listFromForm": "{name}|presets", "sourceType": "ModSettingInt" } },',
        '{ "id": "changes:Presets", "type": "hiddenSwitcher", "groupControl": {1},',
        '  "valueOptions": { "sourceType": "ModSettingBool" } },',
        '{ "id": "own:Presets", "type": "hiddenSwitcher", "groupControl": {2},',
        '  "valueOptions": { "sourceType": "ModSettingBool" } },',
        '{ "id": "about:Presets", "type": "hiddenSwitcher", "groupControl": {3},',
        '  "valueOptions": { "sourceType": "ModSettingBool" } },',
        '{ "id": "preset.about", "type": "text", "html": true, "noTint": true{about},',
        '  "text": "{name}|preset.about", "textFromFormName": true },',
        '{ "id": "sDescribePreset:Presets", "type": "textinput"{own}, "refreshMenu": true,',
        '  "text": "{name}|sDescribePreset", "textFromFormName": true,',
        '  "help": "{name}|sDescribePreset.help", "helpFromFormName": true,',
        '  "valueOptions": { "sourceType": "ModSettingString" } },',
        '{ "type": "button"{changes},',
        '  "text": "{name}|ResetPreset", "textFromFormName": true,',
        '  "help": "{name}|ResetPreset.help", "helpFromFormName": true,',
        '  "action": { "type": "CallExternalFunction", "plugin": "{plugin}", "function": "ResetPreset", "params": [] } },',
        '{ "type": "button"{own},',
        '  "text": "{name}|DeletePreset", "textFromFormName": true,',
        '  "help": "{name}|DeletePreset.help", "helpFromFormName": true,',
        '  "action": { "type": "CallExternalFunction", "plugin": "{plugin}", "function": "DeletePreset", "params": [] } },',
        '{ "id": "sSavePreset:Presets", "type": "textinput"{shown}, "refreshMenu": true,',
        '  "text": "{name}|sSavePreset", "textFromFormName": true,',
        '  "help": "{name}|sSavePreset.help", "helpFromFormName": true,',
        '  "valueOptions": { "sourceType": "ModSettingString" } }',
    },
}

-- log with Bug report logs after Log detail, for a plugin whose EverySwitch
-- lists bTraceLogs.
ROWS.logtraces = table.join(table.slice(ROWS.log, 1, 5), {
    '{ "id": "bTraceLogs:Log", "type": "switcher",',
    '  "text": "{name}|bTraceLogs", "textFromFormName": true,',
    '  "help": "{name}|bTraceLogs.help", "helpFromFormName": true,',
    '  "valueOptions": { "sourceType": "ModSettingBool" } },',
}, table.slice(ROWS.log, 6))

-- The ini lines the library makes, each as its key with the value the plugin
-- ships, see include/hxef/Settings.h. bLockSettings is the lock most plugins
-- name, see LockSwitch there, and sPreset the pick of a plugin with presets,
-- under [Presets].
local INI = {
    sLogLevel = "sLogLevel=info",
    bTraceLogs = "bTraceLogs=false",
    iLogFiles = "iLogFiles=2",
    bLockSettings = "bLockSettings=0",
    sPreset = "sPreset=",
}

-- The highest group number MCM takes. A hidden switch with a higher one
-- hides nothing and is drawn as a row. The lowest is 1: MCM skips a hidden
-- switch of group 0, and a row under 0 always shows.
local MOST_GROUP = 30

-- Stops on a group number that is not 1 to MOST_GROUP in a_text, 1 line of
-- a plugin's config.json or the words of a marker.
local function group_fault(a_text, a_fault)
    for number in a_text:gmatch("%-?%d+") do
        local group = tonumber(number)
        if group < 1 or group > MOST_GROUP then
            a_fault(string.format("MCM takes group numbers from 1 to %d, and %s is none of them", MOST_GROUP, number))
        end
    end
end

-- The group conditions of the Preset rows from a marker's numbers: the
-- groups of its 3 hidden switches, then every group the rows show under,
-- such as the master switch's and LockSettings:Open's, none for rows that
-- always show. {shown} is the condition of the rows that show whenever the
-- block does, and {changes}, {own} and {about} add the group of 1 hidden
-- switch to it, each written as config.json's ', "groupCondition": ...'.
local function presets_fills(a_words, a_fault)
    local groups = {}
    for i = 2, #a_words do
        if not a_words[i]:match("^%d+$") then
            a_fault(string.format("presets takes group numbers, and %s is none", a_words[i]))
        end
        table.insert(groups, a_words[i])
    end
    if #groups < 3 then
        a_fault("presets needs the groups of its 3 hidden switches, changes, own and about, then those the rows show under")
    end
    local shown = table.slice(groups, 4)
    local function condition(a_groups)
        if #a_groups == 0 then
            return ""
        elseif #a_groups == 1 then
            return ', "groupCondition": ' .. a_groups[1]
        end
        return ', "groupCondition": { "AND": [' .. table.concat(a_groups, ", ") .. "] }"
    end
    local function with(a_group)
        local all = table.copy(shown)
        table.insert(all, a_group)
        return condition(all)
    end
    return { shown = condition(shown), changes = with(groups[1]), own = with(groups[2]), about = with(groups[3]) }
end

-- a_text with each marker line replaced through a_with, which is handed the
-- marker's indentation, its words after @hxef and whether a comma follows
-- them, and gives the lines. A marker is a line of its own, "@hxef note 19,".
-- a_plain, when given, is handed every other line with the same fault
-- function, to check it.
local function markers(a_text, a_file, a_with, a_plain)
    local line_break = a_text:find("\r\n", 1, true) and "\r\n" or "\n"
    local out = {}
    local at = 0
    for line in (a_text .. "\n"):gmatch("(.-)\r?\n") do
        at = at + 1
        local function fault(a_why)
            raise("%s line %d: %s", path.filename(a_file), at, a_why)
        end
        local indent, rest = line:match("^(%s*)@hxef%s+(.-)%s*$")
        if indent then
            local comma = rest:sub(-1) == ","
            local words = {}
            for word in (comma and rest:sub(1, -2) or rest):gmatch("%S+") do
                table.insert(words, word)
            end
            for _, made in ipairs(a_with(indent, words, comma, fault)) do
                table.insert(out, made)
            end
        elseif line:lower():match("^%s*@hxef") then
            raise("%s line %d: a marker is @hxef, a blank and its words", path.filename(a_file), at)
        else
            if a_plain then
                a_plain(line, fault)
            end
            table.insert(out, line)
        end
    end
    -- The split above adds 1 empty line at the end when the file ends in a
    -- line break, which the join puts back.
    if out[#out] == "" then
        table.remove(out)
    end
    return table.concat(out, line_break) .. line_break
end

-- Writes a_text into a_dest only when it changes, so a deploy copies the same
-- bytes.
local function written(a_dest, a_text)
    os.mkdir(path.directory(a_dest))
    if not os.isfile(a_dest) or io.readfile(a_dest, { encoding = "binary" }) ~= a_text then
        io.writefile(a_dest, a_text, { encoding = "binary" })
    end
    return a_dest
end

-- The MCM page a plugin ships, written into a_dest from its own a_file with
-- the library's rows in place of each marker line: "@hxef version",
-- "@hxef note <group>", "@hxef lists <group>",
-- "@hxef lockswitches <open group> <shut group>",
-- "@hxef lock <open group> <shut group>", "@hxef log", "@hxef logtraces" or
-- "@hxef presets <changes group> <own group> <about group> <shown groups>",
-- the shown groups 0 or more, see presets_fills.
-- A comma after the marker follows the last row. Stops on an unknown marker,
-- a missing group, and a group number that is not 1 to MOST_GROUP, a
-- marker's or one of the plugin's own groupControl and groupCondition. The
-- plugin's own are read 1 line at a time, so a condition spread over several
-- lines is not checked. Returns a_dest.
-- a_conf:
--   name    the plugin's short name, config.json's modName, "CSFT"
--   plugin  the name F4SE knows the plugin by, "Conditional Saving and Fast Travel"
function join_config(a_file, a_dest, a_conf)
    if not a_conf.name or not a_conf.plugin then
        raise("%s: join_config needs a_conf.name and a_conf.plugin", path.filename(a_file))
    end
    local text = markers(io.readfile(a_file, { encoding = "binary" }), a_file, function (a_indent, a_words, a_comma, a_fault)
        local rows = ROWS[a_words[1] or ""]
        if not rows then
            a_fault(string.format("\"%s\" is no block of the library's rows", a_words[1] or ""))
        end
        group_fault(table.concat(a_words, " ", 2), a_fault)
        local fills = { name = a_conf.name, plugin = a_conf.plugin }
        if a_words[1] == "presets" then
            for slot, fill in pairs(presets_fills(a_words, a_fault)) do
                fills[slot] = fill
            end
        end
        local made = {}
        for i, row in ipairs(rows) do
            local line = a_indent .. row:gsub("{(%w+)}", function (a_slot)
                local fill = fills[a_slot]
                if not fill then
                    fill = a_words[(tonumber(a_slot) or 0) + 1]
                    if not fill or not fill:match("^%d+$") then
                        a_fault(string.format("%s needs a group number %s after its name", a_words[1], a_slot))
                    end
                end
                return fill
            end)
            if i == #rows and a_comma then
                line = line .. ","
            end
            table.insert(made, line)
        end
        return made
    end, function (a_line, a_fault)
        -- A condition is 1 number, a list or a tree of AND and OR lists on 1
        -- line.
        for _, groups in ipairs({ '"group%a+"%s*:%s*(%-?%d+)', '"groupCondition"%s*:%s*(%b[])', '"groupCondition"%s*:%s*(%b{})' }) do
            for found in a_line:gmatch(groups) do
                group_fault(found, a_fault)
            end
        end
    end)
    return written(a_dest, text)
end

-- The ini a plugin ships, written into a_dest from its own a_file with the
-- library's line in place of each marker line, "@hxef iLogFiles", so its
-- key and the value the library makes stay in step. The plugin writes the
-- section and the comment above each. Stops on a key the library does not
-- make. Returns a_dest.
function join_ini(a_file, a_dest)
    local text = markers(io.readfile(a_file, { encoding = "binary" }), a_file, function (a_indent, a_words, a_comma, a_fault)
        local line = INI[a_words[1] or ""]
        if not line or a_comma or #a_words ~= 1 then
            a_fault(string.format("\"%s\" is no ini line of the library's", table.concat(a_words, " ")))
        end
        return { a_indent .. line }
    end)
    return written(a_dest, text)
end

-- The 3 joins above for a plugin with the usual folders: its language files
-- in publish/Translations, its MCM page in publish/MCM/Config/<name> and
-- its ini as publish/<name>.ini, all under the project's root, with Hxef
-- Core in lib/hxefcore. Called by the build with folders of the generated
-- folder and by the release with those of the archive, so both write the
-- same bytes.
-- a_conf:
--   name     the plugin's short name, "CSFT"
--   plugin   the name F4SE knows the plugin by, see join_config
--   presets  optional, true for a plugin with Options::presets, see join
-- a_into, each a folder:
--   translations  takes 1 file per language
--   config        takes config.json
--   ini           optional, takes <name>.ini. Left out by a plugin whose ini
--                 has no marker line and ships as it is
function join_all(a_conf, a_into)
    local root = os.projectdir()
    join(a_into.translations, {
        folder = path.join(root, "publish", "Translations"),
        library = path.join(root, "lib", "hxefcore", "lang"),
        presets = a_conf.presets,
    })
    join_config(path.join(root, "publish", "MCM", "Config", a_conf.name, "config.json"), path.join(a_into.config, "config.json"),
        { name = a_conf.name, plugin = a_conf.plugin })
    if a_into.ini then
        local ini = a_conf.name .. ".ini"
        join_ini(path.join(root, "publish", ini), path.join(a_into.ini, ini))
    end
end
