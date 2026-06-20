#pragma once
#include "azgaar_reader.hpp"
#include <cstdint>
#include <expected>
#include <string>
#include <unordered_map>
#include <vector>

namespace worldgen {

  // Positional hash for deterministic variant selection.
  inline uint32_t hash2(int x, int y, uint32_t seed) noexcept {
    uint32_t h = seed ^ (static_cast<uint32_t>(x) * 2246822519u) ^ (static_cast<uint32_t>(y) * 3266489917u);
    h ^= h >> 16;
    h *= 0x45d9f3bu;
    h ^= h >> 16;
    return h;
  }

  inline constexpr uint16_t k_empty_tile = 0xFFFF;

  /// Terrain classification used internally; maps to tile GIDs via TerrainMapping.
  enum class TerrainType : uint8_t {
    Ocean,
    Beach,
    Plains,
    Hills,
    Mountains,
    Forest,
    Desert,
    Tundra,
    River,
    Road,
  };

  /// Sprite sheet entry loaded from the tilesets list in terrain_mapping.json.
  struct TilesetEntry {
    std::string source; ///< Path to sprite sheet JSON, e.g. "game/data/sprite_sheets/..."
    int tile_count{};   ///< columns × rows, computed from the sheet file.
    uint16_t first_gid{};
  };

  /// Resolved tile GID for one terrain type.
  struct TileRef {
    std::string sheet_basename; ///< e.g. "terrain.json"
    int local_id{};             ///< 0-based index within that sheet.
  };

  struct TerrainMapping {
    std::vector<TilesetEntry> tilesets;
    /// Pre-resolved global IDs per terrain type. More than one = random selection per tile.
    std::unordered_map<TerrainType, std::vector<uint16_t>> gids;
    /// Pre-resolved global IDs per terrain name string (for elevation-based lookup).
    std::unordered_map<std::string, std::vector<uint16_t>> gids_by_name;
  };

  /// Pick a tile GID for a terrain type at tile (tx, ty) using a positional hash for variant selection.
  [[nodiscard]] uint16_t pick_gid(const TerrainMapping &mapping, TerrainType type, int tx, int ty) noexcept;

  /// Load terrain_mapping.json, read each sprite sheet for tile_count, compute first_gids.
  /// @param mapping_path  Path to terrain_mapping.json.
  /// @param project_root  Root used to resolve relative sprite sheet paths.
  [[nodiscard]] std::expected<TerrainMapping, std::string> load_terrain_mapping(const std::string &mapping_path,
                                                                                const std::string &project_root);

  /// Flat 2D grid stored row-major.
  template <typename T> struct Grid {
    int width{};
    int height{};
    std::vector<T> data;

    void resize(int w, int h, T fill) {
      width = w;
      height = h;
      data.assign(static_cast<std::size_t>(w) * static_cast<std::size_t>(h), fill);
    }

    [[nodiscard]] T &at(int x, int y) noexcept {
      return data[static_cast<std::size_t>(y * width + x)];
    }

    [[nodiscard]] T at(int x, int y) const noexcept {
      return data[static_cast<std::size_t>(y * width + x)];
    }

    [[nodiscard]] bool in_bounds(int x, int y) const noexcept {
      return x >= 0 && y >= 0 && x < width && y < height;
    }
  };

  struct ChunkXY {
    int cx{};
    int cy{};
  };

  [[nodiscard]] ChunkXY azgaar_to_chunk(float ax, float ay, float scale_factor, int chunk_size = 16) noexcept;

  /// Paint base terrain for every tile in the world grid from Azgaar full JSON cell data.
  /// Also populates elev_grid with per-tile elevation (0-100) for isometric rendering.
  void paint_ground(Grid<uint16_t> &gid_grid, Grid<uint8_t> &elev_grid, const AzgaarWorld &world, float scale_factor,
                    const TerrainMapping &mapping);

  /// Overlay routes (roads), burgs (settlements), markers, and rivers onto a second grid.
  void paint_features(Grid<uint16_t> &feature_grid, const AzgaarWorld &world, float scale_factor,
                      const TerrainMapping &mapping);

  /// Write one chunk's tilemap JSON file in the engine's existing format.
  /// @param elev_grid    Elevation data (0-100) to be written to ground layer.
  /// @param poi_grid     Optional sparse overlay of burg/marker sprite GIDs
  ///                     (written as "poi" layer, z=1).  Pass nullptr to omit.
  /// @param overlay_grid Optional sparse overlay of border/marker sprite GIDs
  ///                     (written as "overlay" layer, z=2).  Pass nullptr to omit.
  void write_chunk(const std::string &output_dir, int cx, int cy, const Grid<uint16_t> &ground_grid,
                   const Grid<uint8_t> &elev_grid, const Grid<uint16_t> &feature_grid, const TerrainMapping &mapping,
                   int chunk_size = 16, const Grid<uint16_t> *poi_grid = nullptr,
                   const Grid<uint16_t> *overlay_grid = nullptr);

  /// Write manifest.json listing only the provided chunk filenames and world dimensions.
  /// chunks_wide/chunks_tall describe the full grid; chunks lists only written files.
  /// tiles_wide/tiles_tall describe the effective tile extent (non-empty), or 0 to fall back to the full chunk grid.
  void write_manifest(const std::string &output_dir, int chunks_wide, int chunks_tall, float scale_factor,
                      int chunk_size, const std::vector<std::string> &chunks, int tiles_wide = 0, int tiles_tall = 0);

} // namespace worldgen
