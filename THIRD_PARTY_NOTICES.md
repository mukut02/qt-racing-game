# Third-party notices

## Qt 6 (LGPL v3)
Apex Velocity uses Qt 6 (Core, Gui, Widgets, Multimedia, Network, Sql, Test) under the GNU Lesser General Public License v3. Qt is linked dynamically. Packaged builds must ship Qt as shared libraries and keep the Qt license text with them. Source and license: https://www.qt.io/licensing/ and https://code.qt.io/.

## Build and test tooling (not shipped in the game)
- pytest, pytest-asyncio, jsonschema, ruff (MIT / Apache-2.0 / BSD): Python test and lint dependencies listed in `server/requirements-dev.txt`.
- clang-format, clang-tidy (Apache-2.0 with LLVM exceptions).

## Audio and art
All sounds, music and car, scenery and cockpit images are generated procedurally by the project's own code. No third-party audio or image assets are included.
