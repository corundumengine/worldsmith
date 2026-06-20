#pragma once
#include "terrain_painter.hpp"

namespace worldgen {

  /// Classify a normalised elevation [0,1] to a TerrainType.
  [[nodiscard]] inline TerrainType elevation_to_terrain(float elev) noexcept {
    if (elev < 0.22f)
      return TerrainType::Ocean;
    if (elev < 0.26f)
      return TerrainType::Beach;
    if (elev < 0.55f)
      return TerrainType::Plains;
    if (elev < 0.72f)
      return TerrainType::Hills;
    return TerrainType::Mountains;
  }

  /// Classify Azgaar biome ID (0–20) to a TerrainType.
  /// Azgaar biome IDs: 0=Marine,1=Hot desert,2=Cold desert,3=Savanna,4=Grassland,
  /// 5=Tropical,6=Temperate,7=Boreal,8=Tundra,9=Glacier,10=Wetland,11-13=seasonal forests
  [[nodiscard]] inline TerrainType biome_to_terrain(int biome_id, float height_norm) noexcept {
    if (height_norm < 0.22f)
      return TerrainType::Ocean;
    switch (biome_id) {
    case 1:
    case 2:
      return TerrainType::Desert;
    case 3:
    case 4:
      return TerrainType::Plains;
    case 5:
    case 6:
    case 7:
    case 11:
    case 12:
    case 13:
      return TerrainType::Forest;
    case 8:
      return TerrainType::Plains; // Tundra: cold lowland, not ice
    case 9:
      return TerrainType::Tundra; // Glacier: actual ice
    default:
      return elevation_to_terrain(height_norm);
    }
  }

} // namespace worldgen
