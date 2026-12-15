# Hxef Core

A static library for F4SE plugins built on hxef's fork of
[CommonLibF4](https://github.com/hxef/CommonLibF4). A plugin links it into its
own DLL, and that 1 DLL runs on Fallout 4 1.11.240 (AE) and 1.10.163 (OG). The
C++ namespace is `hxef`, and the public headers are in
[`include/hxef`](include/hxef).

## What a plugin gets
* **Start.** The plugin calls `hxef::Run` with 1 `hxef::Options` from
  `F4SE_PLUGIN_LOAD`. Run walks the plugin's feature rows at install, at every
  data load, before every full reset and for every menu movie, hands F4SE's
  messages to the plugin before and after its own work, and checks the game
  version.
* **Patching.** Call sites and function table slots are written for AE and OG,
  each checked before it is written, shared with another DLL's plain hook or
  left to that DLL, and read back as the game runs. Every place belongs to a
  part of the plugin, and the main log and the MCM page name each piece that
  is off and the mod that has it.
* **Settings.** Every setting is read from 2 ini files, the one the plugin
  ships and the player's custom ini beside it, and the MCM page changes it on
  the spot. A change goes into the custom ini 1 key at a time, and every other
  line stays the player's.
* **Language files.** The plugin's lines and the library's own come from 1
  file per language each, with the English compiled in from `en.ini` for any
  line a file lacks.
* **Logs.** The main log, `<name>.log`, and the trace logs for lines that
  arrive in floods each keep the logs of the 10 game starts before.
* **MCM page.** The library answers the values, changes, names and helps of
  the plugin's page, the rows that hide while a setting makes them moot, its
  buttons, the grey lines about parts left to other mods, and the version line
  and Log detail of its main page. A plugin that names a lock switch also gets
  Lock settings there, which asks in vanilla's message box and then locks
  every setting but the Log rows until an ini edit and a game restart.
* **Build modules.** [`xmake/texts.lua`](xmake/texts.lua) writes and checks
  the language keys, [`xmake/sources.lua`](xmake/sources.lua) records what a
  DLL was built from, [`xmake/version.lua`](xmake/version.lua) names the
  version for the files a plugin fills, [`xmake/deploy.lua`](xmake/deploy.lua)
  copies a build into a Mod Organizer 2 mod, and
  [`xmake/release.lua`](xmake/release.lua) holds the checks and the packing of
  a plugin's release task.

### Requirements
* [XMake](https://xmake.io) [3.0.0+]
* C++23 Compiler (MSVC or Clang-CL)

## Adding it to a plugin
Add it as a submodule beside the plugin's `lib/commonlibf4`:
```bat
git submodule add https://github.com/hxef/HxefCore lib/hxefcore
```

Then include it after CommonLibF4 and add it to the plugin's target, as
[Conditional Saving and Fast Travel](https://github.com/hxef/ConditionalSavingAndFastTravel)
does:
```lua
includes("lib/commonlibf4")
includes("lib/hxefcore")

target("CSFT")
    add_deps("hxefcore")
```

Included this way, the library builds on the plugin's own `lib/commonlibf4`,
so 1 copy of CommonLibF4 is in the build. The plugin also writes its own
`Text/Keys.h` from its `en.ini` with `texts.build`, ships 1 language file per
language that `texts.join` writes from its own file and the library's
`lang/<code>.ini`, and defines every function the headers mark "Defined by the plugin.",
and the optional ones only where it has work of its own, see
[ARCHITECTURE.md](ARCHITECTURE.md).

## Building it alone
```bat
git clone --recurse-submodules https://github.com/hxef/HxefCore
cd HxefCore
xmake build
```

Only as a project of its own does it include its own `lib/commonlibf4` and, on
a Linux host, `contrib/linux-cross`. Its `lib/commonlibf4` must then pin the same
commit of the fork as the plugin's. A Linux host cross compiles it as a plugin
does:
```sh
xmake f -p windows -a x64 -m releasedbg --toolchain=xwin-clang-cl
xmake build
```

## License
[GPL-3.0](LICENSE) with the [modding exceptions](EXCEPTIONS) CommonLibF4 carries.
