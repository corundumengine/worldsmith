#include "world_grid.hpp"
#include "terrain_classify.hpp"
#include <array>
#include <bit>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <queue>
#include <vector>

namespace fs = std::filesystem;

namespace worldgen {

  std::expected<WorldGridWithElevation, std::string> paint_terrain_grid(const AzgaarWorld &world, float scale) {
    if (!world.cells.has_value() || world.cells->x.empty())
      return std::unexpected("Azgaar world has no cell data — full JSON export required");

    const int tiles_wide = static_cast<int>(static_cast<float>(world.info.width) * scale);
    const int tiles_tall = static_cast<int>(static_cast<float>(world.info.height) * scale);
    if (tiles_wide <= 0 || tiles_tall <= 0)
      return std::unexpected(std::format("Invalid world dimensions after scaling: {}x{}", tiles_wide, tiles_tall));

    WorldGridWithElevation result;
    result.terrain.resize(tiles_wide, tiles_tall, TerrainType::Ocean);
    result.elevation.resize(tiles_wide, tiles_tall, 0.f);
    result.state.resize(tiles_wide, tiles_tall, -1);

    const auto &cells = *world.cells;
    const std::size_t n = cells.x.size();
    const int area = tiles_wide * tiles_tall;

    // Multi-source BFS: each cell centroid seeds the flood fill.
    std::vector<int32_t> cell_idx(static_cast<std::size_t>(area), -1);
    auto flat = [&](int tx, int ty) noexcept { return ty * tiles_wide + tx; };

    std::queue<std::pair<int, int>> q;
    for (std::size_t i = 0; i < n; ++i) {
      const int tx = static_cast<int>(cells.x[i] * scale);
      const int ty = static_cast<int>(cells.y[i] * scale);
      if (tx < 0 || tx >= tiles_wide || ty < 0 || ty >= tiles_tall)
        continue;
      if (cell_idx[flat(tx, ty)] == -1) {
        cell_idx[flat(tx, ty)] = static_cast<int32_t>(i);
        q.push({tx, ty});
      }
    }

    constexpr std::array<std::pair<int, int>, 4> k_dirs = {{{-1, 0}, {1, 0}, {0, -1}, {0, 1}}};
    while (!q.empty()) {
      auto [tx, ty] = q.front();
      q.pop();
      const int32_t cidx = cell_idx[flat(tx, ty)];
      for (auto [dx, dy] : k_dirs) {
        const int nx = tx + dx, ny = ty + dy;
        if (nx < 0 || nx >= tiles_wide || ny < 0 || ny >= tiles_tall)
          continue;
        if (cell_idx[flat(nx, ny)] == -1) {
          cell_idx[flat(nx, ny)] = cidx;
          q.push({nx, ny});
        }
      }
    }

    // Classify each tile from its nearest Voronoi cell.
    for (int ty = 0; ty < tiles_tall; ++ty) {
      for (int tx = 0; tx < tiles_wide; ++tx) {
        const int32_t cidx = cell_idx[flat(tx, ty)];
        if (cidx >= 0) {
          const float h_norm = cells.h[static_cast<std::size_t>(cidx)] / 100.f;
          const int biome_id = cells.biome.empty() ? -1 : static_cast<int>(cells.biome[static_cast<std::size_t>(cidx)]);
          result.terrain.at(tx, ty) = biome_to_terrain(biome_id, h_norm);
          result.elevation.at(tx, ty) = h_norm;
          const int sidx = cells.state.empty() ? -1 : cells.state[static_cast<std::size_t>(cidx)];
          result.state.at(tx, ty) = sidx;
        }
      }
    }

    // Overlay roads/trails.
    for (const auto &route : world.routes) {
      if (route.group != "roads" && route.group != "trails")
        continue;
      for (const auto &pt : route.points) {
        const int tx = static_cast<int>(pt[0] * scale);
        const int ty = static_cast<int>(pt[1] * scale);
        if (result.terrain.in_bounds(tx, ty))
          result.terrain.at(tx, ty) = TerrainType::Road;
      }
    }

    // Overlay rivers (full JSON only — cell centroid projection).
    for (const auto &river : world.rivers) {
      for (const int cidx : river.cells) {
        if (cidx < 0 || static_cast<std::size_t>(cidx) >= cells.x.size())
          continue;
        const int tx = static_cast<int>(cells.x[static_cast<std::size_t>(cidx)] * scale);
        const int ty = static_cast<int>(cells.y[static_cast<std::size_t>(cidx)] * scale);
        if (result.terrain.in_bounds(tx, ty))
          result.terrain.at(tx, ty) = TerrainType::River;
      }
    }

    // Overlay burg footprints (3×3 plains so settlements are visible at world scale).
    for (const auto &burg : world.burgs) {
      const int tx = static_cast<int>(burg.x * scale);
      const int ty = static_cast<int>(burg.y * scale);
      for (int dy = -1; dy <= 1; ++dy)
        for (int dx = -1; dx <= 1; ++dx)
          if (result.terrain.in_bounds(tx + dx, ty + dy))
            result.terrain.at(tx + dx, ty + dy) = TerrainType::Plains;
    }

    return result;
  }

  // Binary format version 1: [width:uint32_le][height:uint32_le][cells:uint8 * width*height]
  std::expected<void, std::string> save_worldgrid(const fs::path &path, const WorldGrid &grid) {
    std::ofstream f(path, std::ios::binary);
    if (!f)
      return std::unexpected(std::format("Cannot open for writing: {}", path.string()));

    const uint32_t version = 1;
    const auto w = static_cast<uint32_t>(grid.width);
    const auto h = static_cast<uint32_t>(grid.height);
    f.write(reinterpret_cast<const char *>(&version), 4);
    f.write(reinterpret_cast<const char *>(&w), 4);
    f.write(reinterpret_cast<const char *>(&h), 4);
    f.write(reinterpret_cast<const char *>(grid.data.data()), static_cast<std::streamsize>(grid.data.size()));

    if (!f)
      return std::unexpected(std::format("Write error: {}", path.string()));
    return {};
  }

  std::expected<WorldGrid, std::string> load_worldgrid(const fs::path &path) {
    std::ifstream f(path, std::ios::binary);
    if (!f)
      return std::unexpected(std::format("Cannot open: {}", path.string()));

    uint32_t version = 0;
    f.read(reinterpret_cast<char *>(&version), 4);

    uint32_t w{}, h{};
    if (version == 0 || version > 2) {
      // Legacy format: no version header, data starts with width.
      f.seekg(0);
      w = version;
      f.read(reinterpret_cast<char *>(&h), 4);
    } else {
      f.read(reinterpret_cast<char *>(&w), 4);
      f.read(reinterpret_cast<char *>(&h), 4);
    }
    if (!f || w == 0 || h == 0)
      return std::unexpected(std::format("Invalid worldgrid header in: {}", path.string()));

    WorldGrid grid;
    grid.width = static_cast<int>(w);
    grid.height = static_cast<int>(h);
    grid.data.resize(static_cast<std::size_t>(w) * static_cast<std::size_t>(h));
    f.read(reinterpret_cast<char *>(grid.data.data()), static_cast<std::streamsize>(grid.data.size()));

    if (!f)
      return std::unexpected(std::format("Read error (truncated?): {}", path.string()));
    return grid;
  }

  // Binary format version 3: [version:uint32_le=3][width][height][terrain:uint8 * N][elevation:float * N][state:int32 *
  // N]
  std::expected<void, std::string> save_worldgrid(const fs::path &path, const WorldGridWithElevation &grid) {
    std::ofstream f(path, std::ios::binary);
    if (!f)
      return std::unexpected(std::format("Cannot open for writing: {}", path.string()));

    const uint32_t version = 3;
    const auto w = static_cast<uint32_t>(grid.terrain.width);
    const auto h = static_cast<uint32_t>(grid.terrain.height);
    const auto N = static_cast<std::size_t>(w) * static_cast<std::size_t>(h);

    f.write(reinterpret_cast<const char *>(&version), 4);
    f.write(reinterpret_cast<const char *>(&w), 4);
    f.write(reinterpret_cast<const char *>(&h), 4);
    f.write(reinterpret_cast<const char *>(grid.terrain.data.data()),
            static_cast<std::streamsize>(grid.terrain.data.size()));
    f.write(reinterpret_cast<const char *>(grid.elevation.data.data()),
            static_cast<std::streamsize>(N * sizeof(float)));
    f.write(reinterpret_cast<const char *>(grid.state.data.data()), static_cast<std::streamsize>(N * sizeof(int32_t)));

    if (!f)
      return std::unexpected(std::format("Write error: {}", path.string()));
    return {};
  }

  std::expected<WorldGridWithElevation, std::string> load_worldgrid_with_elevation(const fs::path &path) {
    std::ifstream f(path, std::ios::binary);
    if (!f)
      return std::unexpected(std::format("Cannot open: {}", path.string()));

    uint32_t version = 0;
    f.read(reinterpret_cast<char *>(&version), 4);

    uint32_t w{}, h{};
    if (version == 0 || version > 3) {
      return std::unexpected(std::format("Unsupported worldgrid version in: {}", path.string()));
    }

    f.read(reinterpret_cast<char *>(&w), 4);
    f.read(reinterpret_cast<char *>(&h), 4);
    if (!f || w == 0 || h == 0)
      return std::unexpected(std::format("Invalid worldgrid header in: {}", path.string()));

    const auto N = static_cast<std::size_t>(w) * static_cast<std::size_t>(h);

    WorldGridWithElevation result;
    result.terrain.width = static_cast<int>(w);
    result.terrain.height = static_cast<int>(h);
    result.terrain.data.resize(N);
    f.read(reinterpret_cast<char *>(result.terrain.data.data()), static_cast<std::streamsize>(N));

    if (version >= 2) {
      result.elevation.resize(static_cast<int>(w), static_cast<int>(h), 0.f);
      f.read(reinterpret_cast<char *>(result.elevation.data.data()), static_cast<std::streamsize>(N * sizeof(float)));
    }

    if (version >= 3) {
      result.state.resize(static_cast<int>(w), static_cast<int>(h), -1);
      f.read(reinterpret_cast<char *>(result.state.data.data()), static_cast<std::streamsize>(N * sizeof(int32_t)));
    } else {
      result.state.resize(static_cast<int>(w), static_cast<int>(h), -1);
    }

    if (!f)
      return std::unexpected(std::format("Read error (truncated?): {}", path.string()));
    return result;
  }

} // namespace worldgen
