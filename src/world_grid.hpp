#pragma once
#include "terrain_painter.hpp"
#include <expected>
#include <filesystem>
#include <string>

namespace worldgen {

  using WorldGrid = Grid<TerrainType>;

  /// Holds terrain classification, per-tile normalized elevation [0,1], and state membership.
  struct WorldGridWithElevation {
    WorldGrid terrain;
    Grid<float> elevation;
    Grid<int> state; ///< state index from AzgaarStates, -1 = unassigned / no state.
  };

  /// Rasterize an AzgaarWorld into terrain + elevation grids.
  /// Runs the Voronoi BFS to classify terrain, then overlays roads, rivers,
  /// and burg footprints. After this call AzgaarWorld is no longer needed.
  /// @param world  Parsed Azgaar full JSON export.
  /// @param scale  Tiles per Azgaar pixel (same as worldgen --scale).
  [[nodiscard]] std::expected<WorldGridWithElevation, std::string> paint_terrain_grid(const AzgaarWorld &world,
                                                                                      float scale);

  /// Serialize WorldGrid to compact binary (version 1):
  /// [version:uint32_le=1][width:uint32_le][height:uint32_le][terrain:uint8 * width*height]
  [[nodiscard]] std::expected<void, std::string> save_worldgrid(const std::filesystem::path &path,
                                                                const WorldGrid &grid);

  /// Deserialize a WorldGrid from a file written by save_worldgrid().
  [[nodiscard]] std::expected<WorldGrid, std::string> load_worldgrid(const std::filesystem::path &path);

  /// Serialize WorldGridWithElevation to binary (version 3):
  /// [version:uint32_le=3][width:uint32_le][height:uint32_le]
  /// [terrain:uint8 * width*height][elevation:float * width*height][state:int32 * width*height]
  [[nodiscard]] std::expected<void, std::string> save_worldgrid(const std::filesystem::path &path,
                                                                const WorldGridWithElevation &grid);

  /// Deserialize WorldGridWithElevation from a file written by save_worldgrid().
  /// Supports version 1 (terrain only), version 2 (terrain + elevation), version 3 (+ state).
  [[nodiscard]] std::expected<WorldGridWithElevation, std::string>
  load_worldgrid_with_elevation(const std::filesystem::path &path);

} // namespace worldgen
