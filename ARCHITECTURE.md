# How Hxef Core works

Hxef Core is a static library that an F4SE plugin links into its own DLL. It
holds the code that each of hxef's plugins would otherwise repeat:

* starting the plugin and calling its features
* patching shared places in the game's code, and reporting what is left to
  other mods
* the settings and their 2 ini files
* the language files
* the logs
* the answers to the MCM page
* the menu movies
* reads of vanilla data that more than 1 plugin needs

The plugin gives the library 1 `Options` struct of plain constants. It also
defines the tables and hooks that the library declares. Each of these
functions has the comment "Defined by the plugin." above it. A hook marked
optional has a default in the library, so a plugin defines only the hooks it
uses.

Start with `include/hxef/Plugin.h`, then `include/hxef/Feature.h`. Each header
explains what it does and what a plugin must know about it.

2 words come up often. A part is a named group of the plugin's patches, such
as "Manual and quick saves" (`hxef::Part`). A piece is a smaller unit of a
part, such as its "quicksave key" (`hxef::Piece`). When another mod takes a
place, the log and the MCM page name the pieces that are off.

## Folders

```
include/hxef/   the public headers, included as #include "hxef/Settings.h"
src/            the library's own files, included by their path from src, such as #include "Patch/Ledger.h"
lang/           the library's language files, 1 per language
xmake/          the build modules that a plugin's xmake.lua imports
```

A plugin sees only `include`. The headers under `src` are private. Each one
but `pch.h` says in its opening comment whether it is private to its folder or
to the whole library.

## Files

```
include/hxef/
  Plugin.h                 Options and Run, the plugin's hooks for F4SE messages, for the patch recheck at a save load and for the main menu opening, the plugin's version as text, and the name of a save
  Feature.h                what a feature is, its 4 entry points, the plugin's list of features and the compile time checks on that list
  Runtime.h                which game version runs (1.11.240 or OG), and the main log's line about it
  Events.h                 game event sinks registered once, tasks put on F4SE's queue (on every call, at most 1 waiting, or only while a menu is still open on the main thread), whether a thread is the main thread, and a time stamp shared between threads
  Waker.h                  a thread that wakes the plugin's work at a fixed interval and sleeps the rest of the time. The work itself runs on F4SE's queue
  Shown.h                  a task that waits after a loading screen until the place is shown, so a box opened then does not freeze textures that are still blurry
  Forms.h                  the data handler, a form from a plugin file by its ID (with or without a warning), forms from vanilla's default objects, a form's ID, 1 type of extra data on a ref, and a form's name for a log line
  FormKey.h                a form's name for log lines that is the same in every load order and on OG and AE, such as "Fallout4.esm|00000F"
  Vanilla.h                vanilla's names, game settings, the settings of Fallout 4's own ini files, the calendar, Survival, what the player owns, who an actor is to the player (the player, a teammate or a settler), perks and Rads
  Scripts.h                the script VM, the script bound to a form, a script's property or variable read as a number, and a call with 1 argument
  CoSave.h                 the plugin's records in F4SE's co-save, each with its type, version, save, load and revert, handed to F4SE once with the plugin's ID. A record with no bytes at a save is not written
  Save.h                   whether a save is loading, whether the game records changes right now, a flag a thread sets for 1 call, a change recorded before it is written, and the forced record
  Travel.h                 moving the player the way vanilla does under a loading screen, to the marker a fast travel lands on, or a plain move like a door or coc makes
  Snapshot.h               a table built from the load order that other threads can read while it is built again. A feature's Unload empties it
  ListFiles.h              the .ini lists a mod ships in a folder of the plugin's (1 form per line, or a whole form list), read with every error logged and counted, the plugin's MCM line with the last count, the ids of the main page's line that counts the folders in Options::listFolders, and LoadOrderId, a plugin file and an ID inside it turned into a load order ID
  Items.h                  1 object's entry in a ref's inventory, read under the list's lock, how many of it the ref holds, whether a list is the player's, the essential actor that holds a list, and a trader's merchant chest
  ItemKinds.h              what kind of item a record is, read from its own fields and vanilla's default objects, never from a list of forms. It covers inventory types, thrown weapons, armor rating, food and medicine flags, ammo charge, junk that scraps into components, loose mods, keywords and names
  Locks.h                  a ref's lock right now (locked or not, its level and its key), the lock levels by xEdit's names, and Level, the lock's level as vanilla works it out for the ref, a leveled lock too
  Placed.h                 every active plugin file read in load order through vanilla's reader, on its own thread while the main menu shows. It finds the placed refs of every cell with their position, enable parent, level modifier, zone, first location ref type and links, the doors and where they lead, each cell's grid, water, location and zone, and each worldspace's default water and parent. CellAt and CellKey give an outdoor cell from a position and 1 key per cell. A later file's record wins and a deleted record removes it. The plugin's own readers run in the same pass, and Stop ends it at a feature's Unload
  Vmad.h                   a record's scripts read from its VMAD without the script VM, with each property's type and value. It covers a quest's fragment and alias scripts, and the fragment scripts of dialogue lines, scenes, packages, terminals and perks
  Quests.h                 the forms that quests name, read in the pass of Placed.h. That is what an alias forces, creates or is given, what a condition of a quest, alias, objective, topic, dialogue line, scene or branch names, and their scripts' properties. A condition's parameter counts as a form by vanilla's own table of parameter types. A Partial Form record adds to the record before it
  Leveled.h                leveled item lists read down to the items they give. A list inside a list is followed and a loop is cut. It goes through 1 list or folds over many, and says whether a list uses a global or has filter keywords
  Rerolls.h                every call of vanilla's reroll of a world item from its leveled list, in its 4 cases (first attach, respawn, reset and enable), on OG and AE, with whether vanilla really rolled. The plugin's Watch hears each call around vanilla's own
  Rolls.h                  the 5 places where vanilla rolls a leveled list into an inventory or adds an actor's death items, on OG and AE: the hand over of a holder's rolled line, the actor's own death item, the death roll, the kill and the body reset. Each is a place of its own with its own Watch, so a missing one turns only itself off. The kill, the body reset and the own death item raise thread scopes, so the death roll knows its actor, its list and why. At the hand over a Watch may set a result's count, also to 0, and never the array's size
  Random.h                 the roll helper. u is a number from 0 up to but never reaching 1, taken from the top 53 bits of a key's hash. The key is built from plugin file names and the IDs inside each file, never a load order index, so u is the same on OG and AE and in every load order. A stack of n at A percent becomes floor(n x A / 100 + u), at most 65535. A run that is not kept, such as 1 trip, takes a seed from Seed (1 engine per thread) and its draws from that seed's keys through Spread, then Below, Chance, PickAt and Pick turn a draw into a whole number, a hit or an entry picked by weight
  Hash.h                   the fixed 64 bit FNV-1a hash over a text's bytes or over whole numbers 1 at a time. It is the same in every build, unlike std::hash
  Presets.h                the named sets of settings that the plugin's main page picks from. Default is listed under its own name or one the plugin gives. The shipped files in MCM_Presets come in name order or the plugin's order. The player's own presets and changes go in its Custom folder. The pick is kept as [Presets] sPreset
  Settings.h               every switch and number as a Live value with the min and max of its MCM row, the plugin's 1 list of them, a value as the ini writes it, the 2 ini files and the plugin's own read after them, the Settings line, a value set and kept as a page change, the reset to defaults, and the log level
  Ini.h                    changing 1 key in an ini file's text, with every other line kept
  Text.h                   the 3 key tables (the plugin's, the library's and the Preset rows'), the player's language and whether its file has a line, the MCM page's lines (also those with no setting behind them), and the words for parts left to other mods
  Utf8.h                   reading UTF-8 text 1 letter at a time
  Log.h                    the main log, the plugin's other logs, the logs of earlier game starts (as many as iLogFiles keeps), the milliseconds a piece of work took, and a warning said only once
  Trace.h                  the trace logs, for lines that repeat very often, and 1 thread holding back its lines for 1 file
  Parts.h                  the plugin's parts and pieces, the table of patched places and its lookup, which pieces each setting needs, and lists of pieces joined at compile time
  Patch/
    Patch.h                patching a call or a function table slot, shared with another DLL or left to it
    Site.h                 where a call site or a table slot is on 1.11.240 and on OG, and Has, whether the game has every ID a feature needs
    Link.h                 what a hook passes each call on to, and whether the hook acts right now
    Report.h               which pieces of each part are off, and why
  Mcm.h                    the settings page in the Mod Configuration Menu with its hides, buttons and Lock settings, the file a change goes to, the plugin's own numbers, text fields, lists and work on its page, and the words of a text row written while its page shows
  Box.h                    a question in vanilla's message box. It covers the row it starts on (or none), Tab and Escape, the box under a message box mod, how wide its rows may be, vanilla's button words, a box with OK only, and the yes or cancel box of an MCM button
  Hud.h                    the message at the HUD's top left, with vanilla's sound, a throttle and a warning, and a guard against a key that is held down
  Movies.h                 the 1 entry point for Fallout 4's menu movies, and the plugin's work for each movie before and after the main menu's recheck
  Flash.h                  safe reads, writes and calls on a menu movie's objects, and a listener on its stage

src/
  pch.h                    the header every file includes first

  Plugin/
    Run.cpp                Run, F4SE's messages, the main menu opening, the calls into the feature rows, the plugin's version, the name of a save, and the main thread of Events.h
    Feature.cpp            PartOf and FeatureNamed over the plugin's Features
    Runtime.cpp            the game version and its log line
    Waker.cpp              the thread of Waker.h

  Patch/
    Patch.cpp              reading each place before it is patched, and Has of Site.h
    Ledger.h/.cpp          every patched place, noted during its row's Install and written when that Install ends
    Write.h/.cpp           writing a noted place into the game, its Link first
    Sets.cpp               whether a set's hooks run, and the proof that brings a shared set back
    Walk.cpp               following a place's hooks from the outside in, and judging what another DLL left there
    Reach.h/.cpp           reading a loaded module's image, the memory reads that Walk.cpp uses
    Recheck.cpp            every noted place read back while the game runs, shared or left alone
    Changed.h/.cpp         the main log's lines about a place another DLL changed, and the DLL each line names
    MenuWait.h/.cpp        the places that every open of their menu calls, and those menus' opens and closes
    Owners.cpp             who holds a place, and how the main log names them
    Losses.cpp             which pieces of each part are off, and why
    Summary.cpp            the main log's summary of what is left to other mods, what is shared, and what that leaves of each setting

  Parts/
    Parts.cpp              a place's pieces, which pieces each setting needs, and lookups over the plugin's parts
    Pieces.cpp             whether a list of pieces holds a whole part

  Settings/
    Settings.cpp           reading the 2 ini files, reading the lock once, keeping a change in the custom ini, the Settings line and how it prints a value, and numbers kept within their min and max
    Ids.cpp                finding a switch or number by its MCM id or by its key
    IniText.cpp            changing 1 key in an ini file's text, declared in Ini.h

  Presets/
    Shared.h               what this folder's files share. The 2 folders, the held settings, reading a file, and the state under 1 lock
    Presets.cpp            what a preset holds, the start, the list, where a change goes, and the text of a player's own preset
    Files.cpp              reading the 2 folders, the name order, the marks on a file's first line, removing a file and writing a new one
    Values.cpp             the held settings in the base ini's order, and a preset's values stacked and applied
    Read.cpp               reading 1 preset file, with each text checked
    Actions.cpp            a pick, Reset preset, Delete preset, Save as new preset, and the rules for a typed name
    About.cpp              a preset's description, cleaned, shortened and written

  Log/
    LogFiles.cpp           opening the main log and its file sink, which keeps earlier game starts
    Tidy.h/.cpp            removing each log's numbered files past iLogFiles as the main log opens, the plugin's other logs too
    LogLevel.cpp           the main log's level, from sLogLevel or the MCM page, declared in Settings.h
    TraceLog.cpp           the trace logs, their blocks and the lines a thread holds back

  Text/
    Text.cpp               the MCM page's lines by id (such as the main page's version line, Log detail and Log files kept), and the names of parts and settings
    Translations.cpp       reading the player's language file, the line each key gives, and whether the file has it
    FileText.h/.cpp        the rules for a language file, its encoding and the {n} slots of each line
    Lines.h                the library's own keys, for the files that use them
    MenuNotes.cpp          the grey lines about parts left to other mods, and the words that join a list
    MenuPieces.cpp         a part with its pieces in brackets, what still works, and a setting's sentence when pieces are off
    Utf8.cpp               reading UTF-8 text, declared in Utf8.h

  Mcm/
    Mcm.cpp                the library's functions on MCM's code object, the changes not yet written to the custom ini or the plugin's file, a value set and kept, and the reset to defaults
    Bridge.h/.cpp          the page's answers for values, changes, words, text fields and lists
    Hides.cpp              the hidden switches that hide rows while a setting makes them moot
    Buttons.cpp            the buttons of the plugin's pages, the box with OK only and the yes or cancel box of Box.h
    Lock.cpp               Lock settings with its button and box, the refusals while locked, and the greyed rows
    Notes.h/.cpp           the grey rows of each block, and what MCM asks of them
    TopList.cpp            the grey list on the plugin's main page
    Lists.cpp              the main page's line that counts the .ini lists of Options::listFolders, its hidden switch and its grey text
    Held.cpp               every change that Followed hears, first kept within its row's min and max for a plugin with Options::holdNumbers
    Fit.cpp                how tall a grey row may be, and a row cut to fit
    PresetRows.cpp         the Preset rows of a plugin with presets. The list and its pick, the grey line under it, the 2 text fields, Reset preset and Delete preset with their boxes, the 3 hidden switches and the rows' words
    Layout.cpp             MCM's list in None mode while the plugin's page shows, its pages taken out of the left list while the master switch is off, the list filled again after its rows change, a text row's words written while the page shows, and MCM's refresh of the page

  Game/
    Vanilla.cpp            the reads of Vanilla.h
    Forms.cpp              a form's name for a log line
    FormKey.cpp            the names of FormKey.h
    Scripts.cpp            the script VM and a value read as a number
    Save.cpp               the reads and the forced record of Save.h
    CoSave.cpp             F4SE's 3 co-save callbacks, which hand each record of CoSave.h its part
    Travel.cpp             the marker and the move of Travel.h
    Items.cpp              who holds an inventory list, and a trader's merchant chest
    ItemKinds.cpp          the reads of ItemKinds.h
    Locks.cpp              Level of Locks.h
    ListFiles.cpp          the .ini lists read and their forms found, and the last count of each list, declared in ListFiles.h
    Leveled.cpp            the reads of Leveled.h, and compile time checks of the pass and the fold on a small made up load order
    Rerolls.cpp            the reroll's places on both versions and their hooks, declared in Rerolls.h
    Rolls.cpp              the 5 places of Rolls.h, their hooks and their thread scopes
    Placed.cpp             the pass of Placed.h, its thread, the copies of the files it reads, the chunks it reads of each ref, cell and worldspace, and its table
    Quests.cpp             the quest readers of Quests.h in that pass
    Random.cpp             Seed of Random.h, 1 engine per thread

  Empty/
    <header><hook>.cpp     the library's default for 1 optional hook, 1 per file, such as McmButtons.cpp

  UI/
    Movies.cpp             the 1 registration for the menu movies, and each movie as it loads
    Flash.cpp              the safe reads, writes and calls of Flash.h, and its stage listener
    Hud.cpp                the HUD message of Hud.h and its guard
    Shown.cpp              the wait of Shown.h, read from vanilla's fade and texture pass, and WhileMenuHolds of Events.h
    Box.cpp                the plugin's message boxes, asking, and the 2 hooks that let Tab and Escape cancel them
    BoxAsked.h             the list of the plugin's boxes (Box.cpp keeps it and BoxMovie.cpp reads it), and the end of the main log's lines about the box's 2 keys, which Owners.cpp reads
    BoxMovie.cpp           the box in the message box movie. The row it starts on, a press made before it is drawn dropped, its background kept solid, and its rows measured

lang/
  <code>.ini               the library's lines in each of the 12 languages. en.ini is the English the build compiles in
  presets/<code>.ini       the library's lines for the Preset rows, shipped and read only by a plugin with presets

xmake/
  texts.lua                writes the keys header from en.ini and checks every other language file against it, then runs the plugin's own check. It joins the shipped files (the Preset rows' lines only for a plugin with presets), checks each shipped preset's description against its line, and adds the library's MCM rows and ini lines to the plugin's config.json and ini
  sources.lua              the record of what a DLL was built from, for a plugin's release task
  version.lua              the version a plugin fills its files with
  deploy.lua               the copy a plugin's build makes into a Mod Organizer 2 mod, each file renamed over the old one, and the entries for the shipped presets
  release.lua              the shared steps of a plugin's release task. It checks the Nexus Mods texts and the language files, checks that the last build is current, stages the shipped presets, and packs the zip with its times in UTC
```

## What the plugin defines

The plugin defines the 2 enums `hxef::Part` and `hxef::Piece` in full, in its
own header inside namespace `hxef`, with `std::uint8_t` as their base type.
The library declares them without values and knows only the value 0 of each,
`NO_PART` and `NO_PIECE`. In `Part`, the parts that another mod can take come
first, from 1 up. After them come the parts that no mod takes anything from,
starting with `kTrace`. `kTotal` is last.

It must define these functions, which are marked "Defined by the plugin.":

```
hxef/Feature.h      Features
hxef/Parts.h        Parts, PieceRows
hxef/Text.h         PluginEnglish
```

It may define these optional ones, marked "Defined by the plugin, optional.",
when it has work or rows of its own:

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

Most of the library's defaults do nothing. They return an empty table,
nothing for every id, false, or nullptr for `MasterSwitch` and `LockSwitch`.
The defaults of `Numbers`, `EverySwitch` and `SettingsLine` are different.
They read the plugin's `EverySetting`, its 1 list of all its settings. So a
plugin that fills `EverySetting` does not need to write those 3.

Each default is alone in its own file in `src/Empty`. The linker takes a
default from the library only when the plugin's own files do not define that
hook. So the plugin's own definition wins, with no clash.

This works only for hooks in the plugin's own object files, and only if the
plugin follows 3 rules. With lld-link, `add_deps` puts the library before the
plugin's objects on the link line, and the linker reads the objects in order.
If an object calls a hook before the linker has read the object that defines
it, the linker also pulls in the library's default. The link then fails on a
duplicate symbol. So:

* The plugin's code never calls an optional hook itself. It also never calls
  an inline library function that calls one, such as `Settings::MasterOn` and
  `Settings::NumberById`. Instead, the hook returns the result of a plugin
  function, and the plugin's code calls that function.
* Never put a hook in a static library of the plugin's own, and never link
  with `/WHOLEARCHIVE` or `/FORCE:MULTIPLE`.
* Define each hook by its full name, such as
  `std::string hxef::Settings::SettingsLine()`, never inside a
  `namespace hxef::Settings` block. Then the compiler rejects a hook whose name
  or parameters match no declaration. Inside a namespace block, a misspelled
  hook would compile as a new function, and the library's default would link
  in silence.

`hxef/Parts.h` has a consteval check for each table: `PartsInOrder`,
`PiecesInOrder`, `NeedsAbove`, `PartsShown`, `NamesOnce`, `LinksOnce`,
`UnderLeads` and `PlacesOnce`. `hxef/Feature.h` has `RowsHaveParts`,
`NeedsRowsAbove` and `SwitchesNamed` for `Features`. The plugin puts each in a
`static_assert` beside its table.

## How it runs

`F4SE_PLUGIN_LOAD` calls `hxef::Run` with the plugin's `Options`. Run then
does these steps in order:

1. reads both ini files
2. starts F4SE with the trampoline
3. opens the main log and the trace logs
4. writes the version lines. On a game version the fork does not know, it
   stops here and returns false.
5. writes the Settings line
6. registers for F4SE's messages, or returns false if it cannot
7. registers once for the menu movies

When Run returns false, the plugin stays off. The plugin's own load work, such
as handing its co-save records to `hxef::CoSave::Register`, comes after a true
result. The library keeps no co-save record of its own.

A feature is a namespace with up to 4 entry points, plus 1 row in the plugin's
`Features`. The library calls each row's entry points at these moments:

1. **Install**, once, after every plugin has loaded and before any game thread
   runs. This is where code is patched, row by row. If F4SE never reports that
   every plugin has loaded, for example because another plugin broke F4SE's
   start, Install runs at the first data load instead, after a warning in the
   main log.
2. **Load**, each time game data has loaded. That is at game start, and again
   after every full reset. `Text::Load` runs first, so every Load sees the
   player's language.
3. **Unload**, just before a full reset deletes every form. The rows run in
   reverse order here.
4. **OnMovieLoaded**, for each menu movie the game loads, through
   `src/UI/Movies.cpp`.

When a row's switch is left to another mod, Install and OnMovieLoaded skip
that row. Load and Unload still run for it.

The plugin's `OnMovieRecheck` runs twice for each movie. The first call comes
before the library's own work on the movie. For the movie of the main and
pause menus, the second call comes after the library has read every patch
back. For any other movie it comes at the same point in the order. That second
call is the plugin's only hook after the recheck.

Every F4SE message reaches the plugin's `OnMessage` twice, before and after
the library's own work on it. When a save loads or a new game starts,
`OnLoadRecheck` also runs twice, just before and just after every patch is
read back. Each time the main menu opens after game data has loaded, the
library writes a line in the main log and then calls `OnMainMenu`, both in 1
F4SE task.

`g_dataHandler` is set once game data has loaded. `FormIn` in
`include/hxef/Forms.h` uses it to find a form in a plugin file. After a full
reset the player has a new address, so a feature looks up the player each time
and never keeps a pointer to it.

## Patching

A patched call is a `CallSite`. It holds the Address Library ID of the
function and the offset of the call inside it, 1 pair for 1.11.240 and 1 for
OG. Each site is checked before it is written. A slot in a function table is a
`Slot`, with its number on each version. `NO_OG` leaves a place off on OG.
`NO_OG_COVERED` skips a site on OG because another site in its list does the
same work there. `NO_AE` marks a place that only OG has.

`PatchCall` and `PatchPointer` note 1 place. `PatchAll` notes a list of sites.
`PatchTogether` and `Together` note places that only work as a set, so either
all of them are written or none. A `Together` with `NO_WAIT` keeps running
when another DLL later builds on top of one of its places. `Rerolls::Install`
uses one like that for a part that only feeds the trace logs. Each `Rolls`
install notes 1 place alone, so a place lost to another mod or missing on a
game version leaves the other 4 as they are.

Each call names its place with a short `what` text. The plugin's `PiecesAt`
maps that name to the place's pieces. Each hooked call takes 14 bytes of the
trampoline, or 8 for a call through a pointer. So set
`Options::trampolineSize` to the number of hooks times 14, with room to spare.

Places are noted while a row's Install runs, and written when that Install
ends. So the whole row is checked before anything is written. Where another
DLL left a plain hook, the plugin runs on top of it. If the other DLL changed
the place in any other way, the plugin leaves the place to it.

Every place is read back when a save loads, when a new game starts, at every
data load, and each time `MainMenu.swf` loads, the movie of the main and pause
menus. See `include/hxef/Patch/Patch.h`. If a row with a switch loses a place
of its own part, the whole row is left to the other mod and its switch turns
off. In a row with no switch, each set of places is judged on its own.

Every hook passes its call on through its `Link`, with the same arguments, and
never calls the vanilla function by its ID. So a DLL that hooked the place
before keeps working. On each call the hook asks its `Link`, or its set's
`Held`, whether it should act. When it should not, it returns the vanilla
result. The main log and the MCM page name each piece that is off and the mod
that took it. See `include/hxef/Patch/Report.h`.

## Settings

Each bool, float and integer setting of the plugin is an inline
`hxef::Settings::Live`. The plugin passes them to the library through `Gates`
and `EverySetting`, or through `Numbers` and `EverySwitch`. The MCM page
cannot show a setting that none of these lists.

Both ini files are read once, when the game starts. `Options::baseIni` is the
one the plugin ships. `Options::userIni` is the player's custom ini beside it,
and its values win. A key that is in neither file keeps the default from the
plugin's code. The plugin's `OnSettingsRead` runs right after the read. Its
`OnSettingsReport` adds the plugin's own lines when the main log reports the
settings.

The MCM page changes a value right away. So a feature reads a setting with
`GetValue()` each time it uses it, and never keeps a copy. A number can also be
read with `Held()`, which keeps it within the min and max of its MCM row. Those
limits are set where the setting is defined.

`HoldInRange` does the same for every number in memory. With
`Options::holdNumbers` on, the library calls it once at the end of Run, and
before each change that the plugin's `Mcm::Followed` hears. If it changed any
number at the end of Run, the Settings line is written again.

`Keep`, `Drop` and `DropAll` write a change into the custom ini. They change
only the lines of their own keys. `LineFrom` builds the Settings line from the
plugin's list of settings. `ResetToDefaults` puts a list of settings back to
the base ini's values. `SetAndKeep` sets 1 setting the same way a change on
the page does. Once the value has stayed for half a second, it is written to
the custom ini.

The library defines 3 settings itself, so every plugin has them under `[Log]`:
`sLogLevel`, `bTraceLogs` and `iLogFiles`. The page shows `bTraceLogs` only
when `EverySwitch` lists it.

## Language files

Each build writes the plugin's `Text/Keys.h` from its `en.ini`. The header has
1 key per line, plus `KEY_COUNT` and `ENGLISH`. The plugin's `PluginEnglish`
returns `ENGLISH`. The library's own keys are made the same way from
`lang/en.ini`, and the keys of the Preset rows from `lang/presets/en.ini`.

In the game, the plugin's lines and the library's lines are read from 1 file,
`<textFolder><code>.ini`. The game's `sLanguage` setting picks the code. A line
missing from the file falls back to the English compiled into the DLL.

`texts.join` writes the file that the plugin ships. It holds the plugin's own
file, then the library's lines in the same language. For a plugin with
presets, the library's lines for the Preset rows come last. The files in
`lang` are only the library's source and never ship as they are.

A build stops on a broken `en.ini` and warns about an error in any other
language file. A release task stops on any error, through `texts.check`. See
`xmake/texts.lua`. Some plugin lines are not looked up by their key but in
another way, such as by a file name. For those, the plugin can pass its own
`check` to both. It runs after the library's check.

## Logs

The main log is `<name>.log` in `Documents\My Games\<save folder>\F4SE\<name>`.
Every REX log line goes there. When it reaches `Options::logSize`, it moves on
to a new file. Paths in a log start at My Games, so a log that a player posts
never shows their Windows user name.

The trace logs are the files in `Options::traceFiles`, at most 8. They are
written beside the main log while `bTraceLogs` is on. A plugin with no trace
logs leaves the list empty.

Each log keeps as many files as `iLogFiles` says, counting its current file.
The default is 2, so 1 earlier game start is kept. When the main log opens,
the old files past that count are removed for every log, also for the
plugin's other logs named in `Options::otherLogs`.

## MCM page

MCM reads the page from `Data\MCM\Config\<name>\config.json`, whose `modName`
is `Options::name`. The library puts its functions on MCM's code object in
front of MCM's own, and passes on whatever is not for its plugin. So when 2
plugins use the library, each wraps MCM, one over the other.

A setting's id is `key:section`, such as `iSaves:Saving`. A text line's id is
`<name>|` followed by the setting's key, by the key and `.help`, or by a
section's id. A name must fit on 1 line and must not have a comma. A change
applies at once. After it has stayed for half a second, it is written to the
custom ini, or to the file that the plugin's `PluginDestination` names. For a
plugin with presets, it goes where the picked preset says. See
`Presets::Target`.

The plugin gives `hxef::Mcm::OnMovieLoaded` its own row in `Features`. In
config.json, the row that leads each block gets the hidden switches for its
grey rows. The opening comment of `src/Mcm/Notes.cpp` lists them. The blocks
follow the plugin's `SettingLinks`. A `Hide` hides the rows that its
`HideRows` lists. A `Button` runs
`f4se.plugins["<the plugin's F4SE name>"].<id>()`. Its name and help text are
the lines `<id>` and `<id>.help`. The library writes no log line for a button
press, so the button's function writes its own trace line.

The main page, config.json's `content`, shows the library's own lines when it
names their ids:

* `<name>|version`, the version line
* `<name>|Log`, the Log title
* the stepper `iLogLevel:Log`, with `<name>|sLogLevel` and `<name>|sLogLevel.help`
* the slider `iLogFiles:Log`, with `<name>|iLogFiles` and `<name>|iLogFiles.help`

If the plugin has a line with the same id, the plugin's line wins. Otherwise
the plugin needs no code or text for these.

Instead of writing these rows out, config.json can hold a marker line, such as
`@hxef note 19,`. The markers are `version`, `note` (the grey note pair),
`lists`, `lockswitches` and `lock` (together the 4 entries of Lock settings),
`log`, `logtraces` (`log` plus the `bTraceLogs` switch) and `presets`. The
plugin's ini can name the library's keys the same way, such as
`@hxef iLogFiles`. `join_config` and `join_ini` in `xmake/texts.lua` replace
the markers with the real rows and lines when the files are written.

`@hxef lists <group>` gives the grey line that counts the .ini lists of
`Options::listFolders`, such as ".ini lists read: 2, entries: 131.". It shows
while the last read of those files used or skipped at least 1 line, and the
library supplies its text. `join_config` stops on a group number outside 1 to
30, the range MCM accepts. `join_all` runs these 2 joins and the join of the
language files, for a plugin that keeps its files in the usual `publish`
folders. The build and the release task each call it.

A line with no setting behind it, such as the grey line at the top of a page
or a section title, comes from a row of the plugin's `PageLines`. The row
holds the id, the key, and `grey` for a line drawn in grey. A line whose text
changes while the game runs comes from the plugin's `PluginText`.

A number with no setting behind it, such as the picked entry of a list, comes
from the plugin's `PluginValue` and `PluginSet`. So does a slider that shows a
different value than its setting holds. `PluginPageWork` runs every frame
while one of the plugin's pages is open. The plugin's own text fields and
dropdown lists need `Options::mcmTexts`. With it on, the library also wraps
MCM's `GetModSettingString`, `SetModSettingString` and `GetListFromForm`, and
answers them from `PluginString`, `PluginSetString` and `PluginList`.

A plugin whose `LockSwitch` returns a switch can show Lock settings on its main
page the same way:

* the button `<name>|LockSettings` with `<name>|LockSettings.help`, which calls
  the function `LockSettings`
* the grey line `<name>|LockSettings.line`
* the hidden switches `LockSettings:Open`, on while unlocked, and
  `LockSettings:Shut`, on while locked. Their groups hide the button and show
  the line once the settings are locked.

Pressing the button first opens a `hxef::Box` question with CANCEL selected,
so a stray Enter locks nothing. With a message box mod, the box still has a
solid background, and the press that opened it does not also answer it.
Choosing LOCK writes the switch into the custom ini right away and locks the
settings. Only an ini edit and a game restart unlock them. See
`hxef::Settings::Locked`.

While locked, the library refuses every button and every change on the page.
The only changes it lets through are Log detail, Log files kept, and
`bTraceLogs` when `EverySwitch` lists it. A change to the plugin's own number
or text field is refused before the plugin's hook sees it. The plugin's other
pages show their rows greyed out and closed to input. See `src/Mcm/Lock.cpp`.
The main page is never closed.

A plugin with Lock settings also runs `hxef::Box::Install` in the row that
runs `hxef::Mcm::OnMovieLoaded`. That row names a part for the 2 places that
`Box::Install` patches. If none of the plugin's parts fits, it uses one from
`TraceFrom` on.
