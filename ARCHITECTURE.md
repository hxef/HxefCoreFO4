# How the library is put together

Hxef Core is a static library that an F4SE plugin links into its own DLL. It
holds what every plugin of hxef repeats: the start and the walk over the
plugin's features, the patching of shared places and the report of what is left
to other mods, the settings and the 2 ini files, the language files, the logs,
the MCM page's answers and the menu movies. The plugin hands it 1 `Options` of
plain constants and defines the tables and hooks the library declares. Every
such function says "Defined by the plugin." above it. A hook marked optional
has an empty answer of the library's, so a plugin defines only the hooks it
uses.

Read `include/hxef/Plugin.h` next, then `include/hxef/Feature.h`. Each header
says what its piece does and what a plugin must know about it.

## Folders

```
include/hxef/   the public headers, #include "hxef/Settings.h"
src/            the library's own files, with includes written from src, #include "Patch/Ledger.h"
lang/           the library's language files, 1 per language
xmake/          the build modules a plugin's xmake.lua imports
```

A plugin sees only `include`. A header under `src` is private, and its opening
comment ends with "Private to this folder."

## Files

```
include/hxef/
  Plugin.h                 Options with the plugin's words for what a failed menu movie costs it, Run, the F4SE messages the plugin hears, and its work around the recheck at a load and as the main menu opens, the plugin's version as text, and a save's name
  Forms.h                  the data handler, a form of a plugin file by ID with or without a warning, a vanilla default object's form, a form's ID, a ref's extra data of 1 type, and a form named in a log line
  Feature.h                the shape of a feature, its 4 moments, the plugin's list of them and the checks on that list
  Runtime.h                the game version the plugin runs on, 1.11.240 or OG, and the log's line about it
  Events.h                 a game event sink registered once, a task handed to F4SE's queue, as often as asked or at most once, and a moment kept across threads with the wait it starts
  Vanilla.h                vanilla's names, game settings, the settings of Fallout 4's own ini files, calendar, Survival, the player's workbenches and settlers, who an actor is to the player, the player, a teammate or a settler, and Rads
  Scripts.h                the script VM, the script a form is bound to, a script's property or variable as a number, and a call with 1 argument
  Save.h                   a save being applied, a game that records no change now, a mark a thread raises for a call, a change recorded before it is written, and the forced record
  Snapshot.h               a table measured from the load order that other threads read while it is measured again, emptied by a feature's Unload
  ListFiles.h              the lists a mod ships in a folder of the plugin's, 1 form a line or a whole form list, read with every fault in the log and counted, a line of the plugin's own filled with the last count of 1 list or of several added up, for its MCM page, and the ids of the main page's line that counts the folders of Options::listFolders
  Items.h                  the entry of 1 object in a ref's inventory, read under the list's lock, how many of it the ref holds, whether a list is the player's, the essential actor that holds a list, and a trader's merchant chest
  Locks.h                  a ref's lock as it stands, locked or not, its level and its key, and the levels by xEdit's names
  Placed.h                 every active plugin file read in load order through vanilla's reader on a thread of its own while the main menu shows: the placed refs of every cell, the doors and where they lead, a later file's record winning and a deleted one removing, readers of a plugin's own on the same walk, and Stop at a feature's Unload
  Vmad.h                   a record's scripts read from its VMAD with no script VM and no bind, each property's type byte and value, a quest's fragment and alias scripts and the fragment script of a dialogue line, a scene, a package, a terminal and a perk
  Quests.h                 the forms quests name, read in the walk of Placed.h: what an alias forces, creates or is given, what a condition of a quest, an alias, an objective, a topic, a dialogue line, a scene or a branch names, and their scripts' properties, a Partial Form record adding to the copy before it
  Presets.h                the named sets of the plugin's settings its main page picks from: Default under its own name or the plugin's, the shipped files in MCM_Presets in name order or the plugin's, the player's own and their changes in its Custom folder, the pick kept as [Presets] sPreset
  Settings.h               every switch and number as a Live value with its MCM row's ends, the plugin's 1 list of them, a value as the ini writes it, the 2 ini files and the plugin's own reading after them, the Settings line from the plugin's list, a setting set and kept as a page change, the reset to defaults and the log level
  Ini.h                    1 key changed in an ini file's text, every other line kept
  Text.h                   the 2 key tables, the player's language and whether its file has a line, the MCM page's lines, those with no setting behind them among them, and the words for parts left to other mods
  Utf8.h                   reading UTF-8 text 1 letter at a time
  Hash.h                   the fixed 64 bit FNV-1a over a text's bytes or over whole numbers 1 at a time, the same in every build, never std::hash
  Loot.h                   the attach pass: every call of vanilla's reroll of a world item from its leveled list on its 4 roads, first attach, respawn, reset and enable, on OG and AE, and whether vanilla really rolled, heard by the plugin's Watch around vanilla's call
  Random.h                 the roll helper: u from 0 up to but never 1 out of the top 53 bits of a key's hash, the same on OG and AE and in every load order, the key built from plugin file names and IDs inside the file, never a load order index, and the count a stack of n becomes at A percent, floor(n x A / 100 + u) up to 65535
  Log.h                    the main log, the plugin's other logs and the logs of the game starts before, as many as iLogFiles keeps, the milliseconds a piece of work took, and a warning said once
  Trace.h                  the trace logs, for lines that arrive in floods, and a file's lines held by 1 thread
  Parts.h                  the plugin's parts and pieces, the place table and its search, what each setting works through, and piece lists joined while compiling
  Patch/
    Patch.h                patching a call or a function table slot, shared with another DLL or left to it
    Site.h                 where a call site or a table slot is on 1.11.240 and on OG
    Link.h                 what a hook hands on to, and whether it acts now
    Report.h               which pieces of each part are off and why
  Mcm.h                    the settings page in the Mod Configuration Menu, its hides, its buttons, Lock settings, the file a change goes in, and the plugin's own numbers, text fields, lists and page work, and a text row's words written while its page shows
  Box.h                    a question in vanilla's message box, the button it starts on or none, Tab and Escape on it, the box under a message box mod, the room its rows have, vanilla's button words, a box with OK only, and an MCM button's yes or cancel box
  Hud.h                    the line at the HUD's top left, with vanilla's sound, throttle and warning, and a hold against a held key
  Movies.h                 the 1 entry point for Fallout 4's menu movies, and the plugin's work for each before and after the main menu's recheck
  Flash.h                  safe reads, writes and calls on a menu movie's objects, and a listener on its stage

src/
  pch.h                    what every file includes first

  Plugin/
    Run.cpp                Run, F4SE's messages, the main menu opening, the walks over the feature rows, the plugin's version and a save's name
    Feature.cpp            PartOf and FeatureNamed over the plugin's Features
    Runtime.cpp            the game version and the log's line about it

  Patch/
    Patch.cpp              reading each place
    Ledger.h/.cpp          every place patched, noted during its row's install and written once the row's turn ends
    Write.h/.cpp           writing a noted place into the game, the Link first
    Sets.cpp               whether a set's hooks run, and the proof that brings a shared set back
    Walk.cpp               following a place's hooks from the outside in, and judging what another DLL left
    Reach.h/.cpp           reading a loaded module's image, the memory the walk is built on
    Recheck.cpp            every noted place read back as the game runs, shared or left alone
    Changed.h/.cpp         the main log's lines of a place another DLL changed, and the DLL each names
    MenuWait.h/.cpp        the places every open of their menu calls, and those menus' opens and closes
    Owners.cpp             who has a place, and how the main log names them
    Losses.cpp             which pieces of each part are off, and why
    Summary.cpp            the main log's summary: what is left to other mods, what is shared, what that leaves of each setting

  Parts/
    Parts.cpp              a place's pieces, what each setting works through, the lookups over the plugin's parts
    Pieces.cpp             whether a list of pieces holds a whole part

  Settings/
    Settings.cpp           reading the 2 ini files, the lock read once, keeping a change in the custom ini, the Settings line and how it prints a value, and numbers held to their ends
    Ids.cpp                a switch or number found by its MCM id or by its key
    IniText.cpp            1 key changed in an ini file's text, declared in Ini.h

  Presets/
    Shared.h               what the folder's files share: the 2 folders, the held settings, a file read, the state under 1 lock
    Presets.cpp            what a preset holds, the start, the list, where a change goes, and an own preset's text
    Files.cpp              the 2 folders read, the name order, the first line marks, a file removed and a new one written
    Values.cpp             the held settings in the base ini's order, and a preset's stack applied
    Read.cpp               1 preset file read with each text checked
    Actions.cpp            a pick, Reset preset, Delete preset, Save as new preset and the typed name rules
    About.cpp              a preset's description, cleaned, cut and written

  Log/
    LogFiles.cpp           opening the main log and its file sink, which keeps the game starts before
    Tidy.h/.cpp            removing each log's numbered files past iLogFiles as the main log opens, the plugin's other logs among them
    LogLevel.cpp           the main log's level, from sLogLevel or the MCM page, declared in Settings.h
    TraceLog.cpp           the trace logs, their blocks and the lines a thread holds

  Text/
    Text.cpp               the MCM page's lines by id, the main page's version line, Log detail and Log files kept among them, and the names of parts and settings
    Translations.cpp       reading the player's 2 language files, the line each key gives, and whether the file has it
    FileText.h/.cpp        what a language file must be: its encoding and the {n} slots of each line
    Lines.h                the library's own keys, for the files that say them
    MenuNotes.cpp          the grey lines about parts left to other mods, and the words that join a list
    MenuPieces.cpp         a part with its pieces in brackets, what still works, and a setting's sentence with pieces off
    Utf8.cpp               reading UTF-8 text, declared in Utf8.h

  Mcm/
    Mcm.cpp                the library's functions on MCM's code object, the changes the custom ini, or the plugin's file, does not have yet, a setting set and kept, and the reset to defaults
    Bridge.h/.cpp          the page's answers: values, changes, words, text fields and lists
    Hides.cpp              the hidden switches that hide rows while a setting makes them moot
    Buttons.cpp            the buttons of the plugin's pages, the box with OK only and a button's yes or cancel box of Box.h
    Lock.cpp               Lock settings: its button and box, the refusals while locked and the greyed rows
    Notes.h/.cpp           the grey rows of each block, and what MCM asks of them
    TopList.cpp            the grey list on the plugin's main page
    Lists.cpp              the main page's line that counts the list files of Options::listFolders, its hidden switch and its grey
    Held.cpp               every change Followed hears, held within its row's ends first for a plugin with Options::holdNumbers
    Fit.cpp                how tall a grey row may be, and a row cut to fit
    PresetRows.cpp         the Preset rows of a plugin with presets: the list and its pick, the grey line under it, the 2 text fields, Reset preset and Delete preset with their boxes, the 3 hidden switches and the rows' words
    Layout.cpp             MCM's list in None mode while the plugin's page shows, its pages out of the left list while the master switch is off, the list filled again after its rows change, a text row's words written while the page shows, and MCM's refresh of the page

  Game/
    Vanilla.cpp            the reads of Vanilla.h
    Forms.cpp              a form named in a log line
    Scripts.cpp            the script VM and a value as a number
    Save.cpp               the reads and the forced record of Save.h
    Items.cpp              who holds an inventory list, and a trader's merchant chest
    ListFiles.cpp          the list files read and their forms found, and the last count of each list, declared in ListFiles.h
    Loot.cpp               the reroll's places on both versions and their hooks, declared in Loot.h
    Placed.cpp             the walk of Placed.h, its thread, the files' copies it reads, and its table
    Quests.cpp             the quest readers of Quests.h on the walk

  Empty/
    <header><hook>.cpp     the library's answer to 1 optional hook, such as McmButtons.cpp, 1 per file

  UI/
    Movies.cpp             the 1 registration for the menu movies, and each movie as it loads
    Flash.cpp              the safe reads, writes and calls of Flash.h, and its stage listener
    Hud.cpp                the HUD line of Hud.h and its hold
    Box.cpp                the plugin's message boxes, asking, and the 2 hooks that let Tab and Escape cancel them
    BoxAsked.h             the list of the plugin's boxes, which Box.cpp keeps and BoxMovie.cpp reads
    BoxMovie.cpp           the box in the message box movie: the button it starts on, a press made before it is drawn dropped, its background kept solid, its rows measured

lang/
  <code>.ini               the library's lines in each of the 12 languages, en.ini the English the build compiles in
  presets/<code>.ini       the library's lines of the Preset rows, shipped and read only by a plugin with presets

xmake/
  texts.lua                the keys header written from en.ini, every other language file checked against it, the plugin's own check after it, the shipped files joined, the Preset rows' lines only for a plugin with presets, each shipped preset's description checked against its line, and the library's own MCM rows, the Preset rows among them, and ini lines joined into the plugin's config.json and ini
  sources.lua              the record of what a DLL was built from, for a plugin's release task
  version.lua              the version a plugin fills its files with
  deploy.lua               the copy a plugin's build makes into a Mod Organizer 2 mod, each file renamed over the old one, and the shipped presets' entries for it
  release.lua              a plugin's release task's shared steps: the Nexus Mods texts, the language files, the last build judged current, the shipped presets staged, and the zip with its times in UTC
```

## What the plugin defines

The plugin defines the 2 enums `hxef::Part` and `hxef::Piece` in full, in a
header of its own inside namespace `hxef`, with `std::uint8_t` as their type.
The library declares them with no names and knows only 0 of each, `NO_PART`
and `NO_PIECE`. Every part a mod can take comes first, from 1 on, then the
parts no mod takes anything from, `kTrace` first, then `kTotal`.

It also defines these functions, marked "Defined by the plugin.":

```
hxef/Feature.h      Features
hxef/Parts.h        Parts, PieceRows
hxef/Text.h         PluginEnglish
```

And these, marked "Defined by the plugin, optional.", only where it has work or
rows of its own:

```
hxef/Plugin.h       OnMessage, OnLoadRecheck, OnMainMenu
hxef/Parts.h        PiecesAt, SettingLinks
hxef/Settings.h     EverySetting, Gates, Numbers, EverySwitch, MasterSwitch, LockSwitch, SettingsLine,
                    OnSettingsRead, OnSettingsReport, PluginFileName
hxef/Text.h         MenuRows, PageLines, PieceNameRows, PiecePhrases, SideLines
hxef/Patch/Patch.h  WaitMenus, WaitPlaces
hxef/Mcm.h          Hides, PluginShows, PluginText, Followed, PluginDestination, PluginWrote, PluginValue,
                    PluginSet, PluginPageWork, PluginString, PluginSetString, PluginList, Buttons
hxef/Movies.h       OnMovieRecheck
```

The library's own answer to each optional hook is empty: no work, an empty
table, nothing for every id, false, or nullptr for `MasterSwitch` and
`LockSwitch`. Only `Numbers`, `EverySwitch` and `SettingsLine` read the
plugin's `EverySetting`, its 1 list of every setting, so a plugin that lists
its settings there writes none of the 3. Each sits alone in a file of `src/Empty`, so the linker takes it
from the library only when the plugin's own files define none. A plugin that
defines the hook keeps its own, with no clash.

This holds for hooks in the plugin's own object files. `add_deps` with
lld-link puts the library ahead of the plugin's objects on the link line, so
the linker meets each object's calls in order: an object that calls a hook
before the object that defines it is read pulls the library's empty answer
in too, and the link stops on a duplicate symbol. So a plugin's own code calls
the function its hook answers from, never the hook itself, nor an inline
function of the library that calls an optional hook, such as
`Settings::MasterOn` and `Settings::NumberById`. Never put a hook in a static library of the
plugin's own, and never link with `/WHOLEARCHIVE` or `/FORCE:MULTIPLE`. Define
each hook by its full name, such as `std::string hxef::Settings::SettingsLine()`,
never inside a `namespace hxef::Settings` block, so the compiler refuses a hook
whose name or parameters match no declaration, where the library's empty
answer would link in silence.

`hxef/Parts.h` has a consteval check for each table, `PartsInOrder`,
`PiecesInOrder`, `NeedsAbove`, `PartsShown`, `NamesOnce`, `LinksOnce`,
`UnderLeads` and `PlacesOnce`,
and `hxef/Feature.h` has `RowsHaveParts`, `NeedsRowsAbove` and
`SwitchesNamed` for `Features`, which the plugin puts in a `static_assert`
beside each.

## How it runs

`F4SE_PLUGIN_LOAD` calls `hxef::Run` with the plugin's `Options`. Run reads
both ini files, opens F4SE's interfaces with the trampoline, opens the main log
and the trace logs, writes the version line and the Settings line, registers
for F4SE's messages and makes the 1 registration for the menu movies. It
returns false on a game the fork's runtime check does not know, and the plugin
then stays off. The plugin's own load work, such as registering a co-save with
F4SE, follows a true. The library keeps no co-save of its own.

A feature is a namespace with up to 4 entry points and 1 row of the plugin's
`Features`. Run walks the rows:

1. **Install**, once, after every plugin has loaded and before any game thread
   runs. Code is patched, row by row. When F4SE never says that every plugin
   has loaded, as when another plugin broke F4SE's start, Install runs at the
   first data load instead, after a warning in the main log.
2. **Load**, every time game data has loaded: as the game starts, and again
   after every full reset. `Text::Load` runs just before it.
3. **Unload**, just before a full reset deletes every form, in reverse order.
4. **OnMovieLoaded**, for every menu movie the game loads, through
   `src/UI/Movies.cpp`. The plugin's `OnMovieRecheck` runs before the
   library's own work for a movie and again after the main or pause menu's
   recheck, its 1 hook after the recheck.

Every F4SE message reaches the plugin's `OnMessage` twice, before and after the
library's own work for it. At a save load or a new game `OnLoadRecheck` runs
twice more, just before and just after the recheck of every patch. Each time
the main menu opens after game data has loaded, the main log says so and
`OnMainMenu` runs, in 1 task. `g_dataHandler` is set once game data has loaded,
and `FormIn` of `include/hxef/Forms.h` finds a form of a plugin file through it. The player comes back
at a new address after a full reset, so a feature asks for it every time.

## Patching

A call's place is a `CallSite`: an Address Library ID plus the offset of the
call inside that function, 1 pair for 1.11.240 and 1 for OG, checked before it
is written. A function table slot is a `Slot`, its number on each version.
`NO_OG` leaves a place off on OG, `NO_OG_COVERED` skips a site whose
work another site of its list does there, and `NO_AE` is a place only OG has.
`PatchCall` and `PatchPointer` note 1 place, `PatchAll` a list of sites, and
`PatchTogether` or a `Together` notes places that only work whole. A
`Together` with `NO_WAIT`, as `Loot::Install` opens for a trace only part,
keeps running when another DLL builds on top of one of its places later. Each call
names its place by a short `what`, which the plugin's `PiecesAt` turns into
the place's pieces. Each hooked call takes 14 bytes of the trampoline, or 8
for a call through a pointer, so `Options::trampolineSize` is the hooks times
14 with room to spare.

Places are noted while a row's Install runs and written once the row's turn
ends, so a row is checked whole first. Where another DLL left a plain hook, the
plugin runs on top of it, and anything else it leaves to that DLL. Every place
is read back at a save load, a new game, every data load and every time
MainMenu.swf, the movie of the main and pause menus, loads, see
`include/hxef/Patch/Patch.h`. Losing a place of a
switched row's own part leaves the whole row to the other mod and turns its
switch off. In a row with no switch every set stands alone.

Every hook calls its Link with the arguments it was called with, never the
vanilla function by its ID, so the DLL under it keeps working. It asks on
every call whether it acts, through its Link or its set's `Held`, and gives
the vanilla result while it does not. The main log and the MCM page then name
each piece that is off and the mod that has it, see
`include/hxef/Patch/Report.h`.

## Settings

Every bool, float and whole number setting of the plugin is an inline
`hxef::Settings::Live`, handed to the library through `Gates` and
`EverySetting`, or `Numbers` and `EverySwitch`. A setting left out of
them is missing from the MCM page's answers. Both ini files are read once, as
the game starts: `Options::baseIni`, the one the plugin ships, and
`Options::userIni`, the player's custom ini beside it, which wins. A key in
neither keeps the default the plugin wrote. The plugin's `OnSettingsRead` runs
right after, and its `OnSettingsReport` says what it found as the log opens.
The MCM page changes a value on the spot, so a feature reads it with
`GetValue()` where it is used and never copies it out, or `Held()`, which
keeps it within the ends its MCM row has, given where the setting is made.
`HoldInRange` holds every number in memory the same way, and a plugin
whose `Options::holdNumbers` is on has the library call it once as Run ends,
with the Settings line again when it held any, and before each change its
`Mcm::Followed` hears. A change goes into the
custom ini through `Keep`, `Drop` or `DropAll`, which change their keys' lines
alone. `LineFrom` writes the Settings line from the plugin's list of its
settings, and `ResetToDefaults` puts a list of them back to the base ini's
values. `SetAndKeep` sets 1 setting as a change from the page does, kept in
the custom ini once it stands. The library makes `[Log] sLogLevel`,
`[Log] bTraceLogs` and `[Log] iLogFiles` itself, so every plugin has them
under `[Log]`. The page shows `bTraceLogs` only when `EverySwitch` lists it.

## Language files

Each build writes the plugin's `Text/Keys.h` from its `en.ini`, 1 key per line
with `KEY_COUNT` and `ENGLISH`, and the plugin's `PluginEnglish` returns
`ENGLISH`. The library's own keys come the same way from `lang/en.ini`. In the
game both are read from 1 file, `<textFolder><code>.ini`, by `sLanguage`,
with the English compiled in for any line it lacks. The plugin ships that file
as `texts.join` writes it: the plugin's own file, then the library's lines of
the same code. `lang/*.ini` stays the library's source and never ships as it
is. A build stops on a broken
`en.ini` and warns about a fault in any other language file, and `texts.check`
in a release task stops on one, see `xmake/texts.lua`. A plugin that ships
lines found another way than by their key in its code, such as by a file name,
hands both its own `check`, which runs after the library's.

## Logs

The main log is `<name>.log` in `Documents\My Games\<save folder>\F4SE\<name>`,
and every REX line goes there. It moves along at `Options::logSize`, and a log
names a path from My Games on, so a posted log never names a Windows user. The
trace logs are the files of `Options::traceFiles`, at most 8, written beside it
while `bTraceLogs` is on. A plugin with none leaves the list empty.

## MCM page

MCM reads the page from `Data\MCM\Config\<name>\config.json`, whose modName is
`Options::name`. The library puts its functions on MCM's code object in front
of MCM's, so 2 plugins of the library wrap MCM one over the other. A setting's
id is `key:section`, as `iSaves:Saving`, and a line's id is `<name>|` plus the
key, the key and `.help`, or a section's id. A name fits 1 line and has no
comma. A change is written into the custom ini once it has stood for half a
second, into the custom ini or the file the plugin's `PluginDestination`
names. The plugin gives `hxef::Mcm::OnMovieLoaded` a row of its `Features`.
config.json gives every block lead the hidden switches of its grey rows, as
the opening comment of `src/Mcm/Notes.cpp` lists them, and lays its blocks out
as the plugin's `SettingLinks` do. A `Hide` hides as many rows as `HideRows`
names. A `Button` runs
`f4se.plugins["<the plugin's F4SE name>"].<id>()`, and its name and help are
the lines `<id>` and `<id>.help`. The library writes no line for a press, so
a press's function writes its own trace line. The main page, config.json's `content`, gets
the library's own lines by naming their ids: `<name>|version`, the version
line, `<name>|Log`, the Log title, the stepper `iLogLevel:Log` with
`<name>|sLogLevel` and `<name>|sLogLevel.help`, and the slider `iLogFiles:Log`
with `<name>|iLogFiles` and `<name>|iLogFiles.help`. A plugin line of the
same id wins, and a plugin needs no code or text of its own for them. Its
config.json may name these rows, the grey note pair and Lock settings' 4
entries by a marker line, such as `@hxef note 19,`, and its ini the
library's keys by `@hxef iLogFiles`, which `join_config` and `join_ini` of
`xmake/texts.lua` fill as the files are staged. `@hxef lists <group>` gives
the grey line that counts the list files of `Options::listFolders`, "List
files read: 2, entries: 131.", shown while their last reads took a line or
left one out, answered by the library in its own words. `join_config` stops on a group
number that is not 1 to 30, the numbers MCM takes. `join_all` runs these 2
and the join of the language files for a plugin with the usual `publish`
folders, once for the build and once for the release.

A line with no setting behind it, such as the grey line at the top of a page
or a section title, is a row of the plugin's `PageLines`, its id and its key,
and its `grey` for a line drawn in the grey rows' colour.
A line whose words change as the
game runs is the plugin's `PluginText`.

A number with no setting behind it, such as a list's pick, and a slider shown
from another point than its setting's are the plugin's `PluginValue` and
`PluginSet`. `PluginPageWork` runs every frame while a page of the plugin's
shows. Text fields and dropdown lists of its own need `Options::mcmTexts`,
which has the library wrap MCM's `GetModSettingString`, `SetModSettingString`
and `GetListFromForm` too, answered from `PluginString`, `PluginSetString` and
`PluginList`.

A plugin whose `LockSwitch` names a switch gets Lock settings on its main page
in the same way: the button `<name>|LockSettings` with
`<name>|LockSettings.help`, whose function is `LockSettings`, the grey line
`<name>|LockSettings.line`, and the hidden switches `LockSettings:Open`, on
while unlocked, and `LockSettings:Shut`, on while locked, whose groups hide the
buttons and show the line. A press asks first in `hxef::Box`, with the
highlight on CANCEL, so a stray Enter locks nothing. Under a message box mod
the box stays solid, and the press that opened it answers nothing. LOCK
writes the switch into the custom ini at once and locks the session, see
`hxef::Settings::Locked`. While locked every change from the page but those
of Log detail, Log files kept and, when `EverySwitch` lists it, `bTraceLogs`,
and every button, is refused, a change of the
plugin's own number or text field before its hook sees it, and the
plugin's other pages show their rows greyed and shut, see `src/Mcm/Lock.cpp`.
The main page is never shut. The row that runs `hxef::Mcm::OnMovieLoaded`
also runs `hxef::Box::Install` and names a part for its 2 places, one from
`TraceFrom` on when no part of the plugin's fits.
