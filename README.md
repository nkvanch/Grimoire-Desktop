# Grimoire Desktop

Grimoire is a character sheet and table companion for fifth edition tabletop play. This is its desktop app, written in C++ with Qt, for
Windows (and the engine builds and is tested on Linux too). The phone app lives at [nkvanch/Grimoire](https://github.com/nkvanch/Grimoire);
the two read the same character files and content packs, and can sit at the same table.

It is an early alpha. Expect rough edges, and please say what you find.

The website, with what it does and how to use it: [nkvanch.github.io/Grimoire-Desktop](https://nkvanch.github.io/Grimoire-Desktop/).

## Download

**Windows (64-bit) alpha:** [Download Grimoire-Desktop-0.1.1-alpha-windows-x64.zip](https://github.com/nkvanch/Grimoire-Desktop/releases/download/v0.1.1-alpha/Grimoire-Desktop-0.1.1-alpha-windows-x64.zip)
(about 62 MB), or open the [latest release](https://github.com/nkvanch/Grimoire-Desktop/releases/latest) for the checksum and what
changed.

To install it:

1. Download the zip and unzip it anywhere you like (right-click it, then "Extract All...").
2. Open the folder and run `Grimoire.exe`. Keep the `packs` folder next to it: that is where the SRD content is read from.
3. Windows may say it protected your PC, because the program is not signed yet. Choose "More info", then "Run anyway".

Nothing is installed into Windows. Your characters, homebrew and campaigns are kept in your user folder (`%APPDATA%\Grimoire`), not in
the program's folder, so to update you unzip the new version in place of the old one, and to remove the program you delete its folder.

There is no download for other systems yet; you can build it from the source (below).

## What it does

- **Characters:** make one step by step, or by hand, under the 2014 or the 2024 rules; level up with a preview of every change before it
  is made; a sheet that does the arithmetic and shows where each number comes from; undo and a history of every change.
- **Library:** the rules content it ships with, searchable.
- **Homebrew:** builders for your own classes, subclasses, species, backgrounds, feats, spells, items, monsters and conditions, made from
  the same parts the shipped rules are made from, with a test bench to try them on a character before a game.
- **Campaigns:** the house rules a table plays by, and what the campaign allows.
- **Live play:** a room on your own network (no internet needed, a phone's hotspot works): players join from the desktop or the phone app
  by a short code, the DM runs fights and effects, players see what the DM lets them see. Connections between desktop copies are
  encrypted; the phone app's are not yet. If the host's computer goes, another device in the room takes it over.

## What content is in it

Only the System Reference Documents: SRD 5.1 and SRD 5.2.1 (CC-BY-4.0, by Wizards of the Coast). Nothing else from the published books is
included. You can add your own homebrew, or import packs you have the right to use.

A few of the private development repository's tests are built on content outside the SRD; they are not in this repository.

## Build

You need CMake 3.20 or newer, a C++20 compiler, Python 3, and for the window Qt 6.8 (the build has been used with Qt 6.8.3 and Visual
Studio 2022 on Windows). The other libraries are downloaded by CMake on the first configure.

The engine and its tests, without Qt:

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

The window too (Windows, from a Visual Studio developer prompt, with Qt's folder given):

```
cmake -S . -B build-ui -G Ninja -DCMAKE_BUILD_TYPE=Release -DGRIMOIRE_BUILD_UI=ON -DCMAKE_PREFIX_PATH=C:\Qt\6.8.3\msvc2022_64
cmake --build build-ui
```

`build-ui.bat` does the same with the paths the author uses; set `GRIMOIRE_QT` and `GRIMOIRE_VS` to yours. The program is
`build-ui\ui\grimoire_ui.exe`.

## How the code is laid out

`core/` is the engine: the rules (`core/ruleset/dnd5e`), the content and pack format, characters, campaigns and live play. It has no Qt in
it. `ui/` is the window (Qt Quick). `tests/` and `ui/tests/` are the suites. The architecture, and the rules the code keeps to, are in
[docs/architecture](docs/architecture/README.md), [docs/CODING_RULES.md](docs/CODING_RULES.md) and the wire protocol in
[docs/CONTRACTS.md](docs/CONTRACTS.md). `python tools/architecture/check.py --strict` checks the layers.

## License

The code is free software under the GNU General Public License v3.0 or later. The SRD content is CC-BY-4.0. See [NOTICE.md](NOTICE.md)
for what is licensed how, [TRADEMARKS.md](TRADEMARKS.md) for the name and logo, and
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) for the libraries it uses.

Grimoire is not affiliated with, endorsed by, or sponsored by Wizards of the Coast.
