# Hxef Core

Hxef Core is a static C++ library for Fallout 4 F4SE plugins. A plugin links it
into its own DLL, and that DLL then runs on both AE (1.11.240) and OG
(1.10.163). It holds the code that 3 mods share: Native Equipment Condition,
Conditional Saving and Fast Travel, and Adjustable Loot Amounts.

The public headers are in [`include/hxef`](include/hxef), and the C++
namespace is `hxef`.

## What a plugin gets
* **Start and features.** The plugin calls `hxef::Run` once from
  `F4SE_PLUGIN_LOAD`. The library then calls each feature after every plugin
  has loaded, at each data load, before each full reset and each time a menu
  loads.
* **Patches that work with other mods.** Each patch is checked before it is
  written, on AE and OG. If another DLL already hooked the same place, and
  the place still leads to the start of a function in that DLL, the plugin's
  hook goes in front and hands each call on to it. Otherwise the plugin leaves
  the place to that mod.
  The log and the MCM page say what was left and to which mod.
* **Settings.** Settings come from the ini the plugin ships and from the
  player's custom ini beside it. The MCM page changes them right away. Only
  the changed key is written to the custom ini, so the player's other lines
  stay as they are.
* **MCM page.** The library handles the plugin's MCM page. That covers values,
  changes, names, help texts, rows that hide when a setting makes them moot,
  buttons, and grey lines about what other mods took over. It can also add
  the Log rows, a Lock settings button and named presets.
* **Translations.** Each language has 1 file with the plugin's lines and the
  library's lines. English is built into the DLL, so a line missing from a
  file shows in English.
* **Logs.** A main log, plus trace logs for lines that repeat very often. Each
  log also keeps the logs of earlier game starts, 1 by default and up to 9.
* **Game helpers.** Reads of vanilla settings, forms, inventories, locks,
  leveled lists and scripts. A reader that goes through the plugin files in
  the background while the main menu shows. Hooks on vanilla's reroll of world
  loot, on its rolls into a container's or an actor's inventory and on an
  actor's death items. A hash and a roll that give the same result in every
  load order, and draws from a random seed. The plugin's own records in
  F4SE's co-save.
* **Build scripts.** xmake modules that write and check the language files,
  add the library's MCM rows and ini lines to the plugin's files, copy a build
  into a Mod Organizer 2 mod and pack a release.

## What it needs
* hxef's [fork of CommonLibF4](https://github.com/hxef/CommonLibF4).
* [xmake](https://xmake.io) 3.0.0 or later.
* A C++23 compiler, MSVC or clang-cl.
* Fallout 4 1.11.240 (AE) or 1.10.163 (OG). Other game versions are not
  supported.

## Adding it to a plugin
Add it as a submodule beside the plugin's `lib/commonlibf4`:
```bat
git submodule add https://github.com/hxef/HxefCoreFO4 lib/hxefcore
```

In the plugin's `xmake.lua`, include it after CommonLibF4 and add it to the
plugin's target:
```lua
includes("lib/commonlibf4")
includes("lib/hxefcore")

target("MyPlugin")
    add_rules("commonlibf4.plugin", {
        name = "My Plugin",
        author = "me",
        description = "What it does",
        options = { old_gen = true }
    })
    add_deps("hxefcore")
```

`old_gen = true` lets the DLL load on OG. Included this way, the library
builds against the plugin's own `lib/commonlibf4`, so the build has only 1 copy
of CommonLibF4.

The plugin then:
* calls `hxef::Run` from `F4SE_PLUGIN_LOAD`
* defines every function that a header marks "Defined by the plugin." The
  ones marked optional have a default in the library, so the plugin defines
  only those it needs.
* calls `texts.build` in its `before_build` to write its `Text/Keys.h` from
  its `en.ini`
* calls `texts.join_all` in the same `before_build` to write the language
  files, `config.json` and ini it ships. It reads the plugin's own files from
  `publish/Translations`, `publish/MCM/Config/<name>/config.json` and
  `publish/<name>.ini`, with `<name>` the plugin's short name, as
  [`xmake/texts.lua`](xmake/texts.lua) says.
* builds with `/utf-8`, because its English text is compiled in as UTF-8

[ARCHITECTURE.md](ARCHITECTURE.md) explains how the library works inside.

## Building it alone
```bat
git clone --recurse-submodules https://github.com/hxef/HxefCoreFO4
cd HxefCoreFO4
xmake build
```

Built alone, it uses its own `lib/commonlibf4` submodule. Keep that submodule
on the same commit of the fork as your plugin uses. On Linux it cross
compiles for Windows through the `contrib/linux-cross` submodule:
```sh
xmake f -p windows -a x64 -m releasedbg --toolchain=xwin-clang-cl
xmake build
```

## License
[GPL-3.0](LICENSE), with the same [modding exceptions](EXCEPTIONS) as
CommonLibF4.
