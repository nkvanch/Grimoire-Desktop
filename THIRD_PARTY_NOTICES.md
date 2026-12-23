# Third-party notices

The desktop app uses these libraries. None of their code is kept in this repository: CMake downloads each at the version named in
`CMakeLists.txt` on the first configure (Qt is installed separately). Each is under its own licence.

| Library | Used for | Licence |
| --- | --- | --- |
| [Qt 6](https://www.qt.io/) (Core, Gui, Qml, Quick, Network, and others) | the window | GNU LGPL v3 (used as shared libraries) |
| [nlohmann/json](https://github.com/nlohmann/json) | JSON for packs, characters and the wire | MIT |
| [Monocypher](https://monocypher.org/) | signatures and encryption (Ed25519, X25519, XChaCha20-Poly1305, BLAKE2b) | CC0 1.0 or BSD 2-Clause, at the user's choice |
| [tl::expected](https://github.com/TartanLlama/expected) | results that carry an error | CC0 1.0 |
| [SQLite](https://www.sqlite.org/) | the local stores | Public domain |
| [EB Garamond](https://github.com/octaviopardo/EBGaramond12), [Atkinson Hyperlegible Next](https://github.com/googlefonts/atkinson-hyperlegible-next) | the typefaces, shipped as "Grimoire Display" and "Grimoire Text" (`ui/fonts`) | SIL Open Font License 1.1 |
| [Phosphor Icons](https://phosphoricons.com/) | the icons, drawn into those typefaces | MIT |
| [Catch2](https://github.com/catchorg/Catch2) | the tests (not shipped in the program) | Boost Software License 1.0 |

A build of the program that bundles Qt's libraries passes on Qt's LGPL terms for them: the user may replace those libraries with their own
build of Qt.

The Linux AppImage also carries the shared libraries it needs that a distribution may not have (such as ICU and some X11 helper
libraries), each under its own licence. They are in `usr/lib` inside it: `--appimage-extract` unpacks it, and the unpacked folder's
`AppRun` starts the program with any library replaced.
