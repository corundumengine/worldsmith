# Worldsmith

[![Language](https://img.shields.io/badge/language-C++-blue.svg)](https://isocpp.org/)
[![Standard](https://img.shields.io/badge/c%2B%2B-23-blue.svg)](https://en.wikipedia.org/wiki/C%2B%2B23)

<p align="center">
  <a href="https://corundumengine.com">
    <img src="misc/logo.png" width="400" alt="Cordundum Engine logo">
  </a>
</p>

Map creation tool for the Corundum Engine. Import Azgaar fantasy maps, paint terrain, place settlements, and export tilemap chunks. **Pre-alpha — under active development, expect breakage.**

## Build

```sh
cmake --preset debug && cmake --build --preset build
cmake --build --preset format     # clang-format all sources
```

Requires CMake 3.28+ and a C++23 compiler. Dependencies (nlohmann/json, ImGui, GLFW, sokol, stb) are fetched automatically via FetchContent.

## Run

```sh
build/worldsmith
```

## Usage

1. **Import** — File → Import Azgaar JSON to load a `.json` world export from [Azgaar's Fantasy Map Generator](https://azgaar.github.io/Fantasy-Map-Generator/)
2. **Paint** — Select a terrain type from the palette and click/drag on the map to paint tiles. Adjust elevation with the slider. Hold right-click to pan, scroll to zoom.
3. **Place** — Use Place Burg or Place Marker mode to position settlements and points of interest on the map.
4. **Export** — File → Export writes tilemap chunk JSON files and a world manifest in the format consumed by the Corundum Engine.

## Output

Export produces a directory of chunk files and a manifest:

- **`chunk_{x}_{y}.json`** — Tilemap data for each 128×128-tile chunk (GID layer, collisions, portals)
- **`world_manifest.json`** — World bounds, spawn position, and chunk grid

## Dependencies

| Library                                           | Purpose             |
| ------------------------------------------------- | ------------------- |
| [nlohmann/json](https://github.com/nlohmann/json) | JSON parsing/output |
| [ImGui](https://github.com/ocornut/imgui)         | Immediate-mode GUI  |
| [GLFW](https://github.com/glfw/glfw)              | Windowing and input |
| [sokol](https://github.com/floooh/sokol)          | GPU rendering       |
| [stb](https://github.com/nothings/stb)            | Image loading       |

## License

Apache-2.0 — see [LICENSE](LICENSE) for details.
