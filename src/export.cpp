#include "export.hpp"
#include "terrain_painter.hpp"
#include <algorithm>
#include <filesystem>
#include <format>
#include <print>
#include <string>
#include <string_view>
#include <vector>

namespace fs = std::filesystem;

namespace tools::worldedit {

  // Elevation-based terrain name lookup for worldedit sprites.
  // Returns the terrain name used in worldedit_terrain_mapping.json.
  static std::string elevation_terrain_name(worldgen::TerrainType type, float elev) noexcept {
    switch (type) {
    case worldgen::TerrainType::Ocean:
      return elev < 0.15f ? "ocean_deep" : "ocean_shallow";
    case worldgen::TerrainType::Beach:
      return "beach";
    case worldgen::TerrainType::Plains:
      if (elev < 0.35f)
        return "plains_low";
      if (elev < 0.45f)
        return "plains_mid";
      return "plains_high";
    case worldgen::TerrainType::Hills:
      if (elev < 0.63f)
        return "hills_low";
      if (elev < 0.72f)
        return "hills_mid";
      return "hills_high";
    case worldgen::TerrainType::Mountains:
      if (elev < 0.90f)
        return "mountains_low";
      if (elev < 0.95f)
        return "mountains_mid";
      return "mountains_high";
    case worldgen::TerrainType::Forest:
      return "forest";
    case worldgen::TerrainType::Desert:
      return "desert";
    case worldgen::TerrainType::Tundra:
      return "tundra";
    case worldgen::TerrainType::River:
      return "river";
    case worldgen::TerrainType::Road:
      return "road";
    default:
      return "plains_mid";
    }
  }

  // Pick a GID from the worldedit mapping using elevation-based terrain name.
  static uint16_t pick_worldedit_gid(const worldgen::TerrainMapping &mapping, worldgen::TerrainType type, float elev,
                                     int tx, int ty) noexcept {
    const std::string name = elevation_terrain_name(type, elev);
    const auto it = mapping.gids_by_name.find(name);
    if (it == mapping.gids_by_name.end() || it->second.empty())
      return worldgen::k_empty_tile;
    if (it->second.size() == 1)
      return it->second[0];
    const uint32_t h = worldgen::hash2(tx, ty, 0x9e3779b9u);
    return it->second[h % it->second.size()];
  }

  /// Compute bounding box of all tiles belonging to the selected state.
  static void compute_state_crop(const EditorState &state, int &crop_x, int &crop_y, int &crop_w, int &crop_h) {
    crop_x = state.grid.width;
    crop_y = state.grid.height;
    crop_w = 0;
    crop_h = 0;
    for (int ty = 0; ty < state.grid.height; ++ty) {
      for (int tx = 0; tx < state.grid.width; ++tx) {
        if (state.state_grid.in_bounds(tx, ty) && state.state_grid.at(tx, ty) == state.selected_state_idx) {
          crop_x = std::min(crop_x, tx);
          crop_y = std::min(crop_y, ty);
          crop_w = std::max(crop_w, tx + 1);
          crop_h = std::max(crop_h, ty + 1);
        }
      }
    }
    crop_w = crop_w - crop_x;
    crop_h = crop_h - crop_y;
  }

  std::expected<void, std::string> export_world(const EditorState &state) {
    // Load terrain mapping — use worldedit mapping if available, otherwise fall back to export_mapping_path.
    const std::string mapping_path =
        state.worldedit_mapping_path.empty() ? state.export_mapping_path : state.worldedit_mapping_path;
    auto mapping_result = worldgen::load_terrain_mapping(mapping_path, ".");
    if (!mapping_result)
      return std::unexpected(mapping_result.error());
    const auto &mapping = *mapping_result;

    const int gw = state.grid.width;
    const int gh = state.grid.height;
    const int chunk_size = state.export_chunk_size;
    const float scale = state.export_scale;

    // Determine crop region: state selection takes priority, fall back to manual crop.
    int crop_x, crop_y, crop_w, crop_h;
    if (state.selected_state_idx >= 0) {
      compute_state_crop(state, crop_x, crop_y, crop_w, crop_h);
    } else {
      const bool use_crop = state.crop_w > 0 && state.crop_h > 0;
      crop_x = use_crop ? std::clamp(state.crop_x, 0, gw) : 0;
      crop_y = use_crop ? std::clamp(state.crop_y, 0, gh) : 0;
      crop_w = use_crop ? std::min(state.crop_w, gw - crop_x) : gw;
      crop_h = use_crop ? std::min(state.crop_h, gh - crop_y) : gh;
    }

    if (crop_w <= 0 || crop_h <= 0)
      return std::unexpected("Crop region is empty — nothing to export");

    // Split WorldGrid into ground (everything) and features (Road/River) layers.
    // Use elevation-based sprite selection for ground tiles.
    // Track the effective tile extents (non-empty tiles) as we go.
    worldgen::Grid<uint16_t> ground_grid;
    worldgen::Grid<uint16_t> feature_grid;
    worldgen::Grid<uint8_t> elev_grid;
    ground_grid.resize(crop_w, crop_h, worldgen::k_empty_tile);
    feature_grid.resize(crop_w, crop_h, worldgen::k_empty_tile);
    elev_grid.resize(crop_w, crop_h, 0);

    int min_col = crop_w, min_row = crop_h, max_col = 0, max_row = 0;
    for (int ty = 0; ty < crop_h; ++ty) {
      for (int tx = 0; tx < crop_w; ++tx) {
        const int sx = crop_x + tx;
        const int sy = crop_y + ty;
        // Ground/feature layer always keeps all tiles intact — the overlay layer
        // below marks tiles outside the state boundary so you can see the border.
        const worldgen::TerrainType t = state.grid.at(sx, sy);
        const float elev = state.elevation_grid.in_bounds(sx, sy) ? state.elevation_grid.at(sx, sy) : 0.f;
        elev_grid.at(tx, ty) = static_cast<uint8_t>(std::clamp(static_cast<int>(elev * 100.f), 0, 255));
        uint16_t gid;
        if (t == worldgen::TerrainType::Road || t == worldgen::TerrainType::River) {
          gid = pick_worldedit_gid(mapping, t, elev, tx, ty);
          feature_grid.at(tx, ty) = gid;
        } else {
          gid = pick_worldedit_gid(mapping, t, elev, tx, ty);
          ground_grid.at(tx, ty) = gid;
        }
        if (gid != worldgen::k_empty_tile) {
          min_col = std::min(min_col, tx);
          min_row = std::min(min_row, ty);
          max_col = std::max(max_col, tx);
          max_row = std::max(max_row, ty);
        }
      }
    }

    // Create output directory.
    std::error_code ec;
    fs::create_directories(state.export_output_dir, ec);
    if (ec)
      return std::unexpected(std::format("Cannot create output dir '{}': {}", state.export_output_dir, ec.message()));

    // ── Build POI grid from burgs and markers ──────────────────────────────
    auto poi_sprite_name = [](const std::string &group) -> std::string_view {
      if (group == "capital")
        return "burg_capital";
      if (group == "city")
        return "burg_city";
      if (group == "town")
        return "burg_town";
      if (group == "village")
        return "burg_village";
      if (group == "fort")
        return "burg_fort";
      return "burg_town";
    };
    auto marker_sprite_name = [](const std::string &type) -> std::string_view {
      if (type == "volcanoes")
        return "marker_volcano";
      if (type == "mountains")
        return "marker_mountain";
      return "marker";
    };
    auto poi_gid = [&](const std::string_view name, int tx, int ty) -> uint16_t {
      const auto it = mapping.gids_by_name.find(std::string{name});
      if (it == mapping.gids_by_name.end() || it->second.empty())
        return worldgen::k_empty_tile;
      if (it->second.size() == 1)
        return it->second[0];
      return it->second[worldgen::hash2(tx, ty, 0x9e3779b9u) % it->second.size()];
    };

    worldgen::Grid<uint16_t> poi_grid;
    poi_grid.resize(crop_w, crop_h, worldgen::k_empty_tile);

    auto poi_in_state = [&](float wx, float wy) noexcept {
      if (state.selected_state_idx < 0)
        return true;
      const int cx = static_cast<int>(wx);
      const int cy = static_cast<int>(wy);
      return state.state_grid.in_bounds(cx, cy) && state.state_grid.at(cx, cy) == state.selected_state_idx;
    };

    for (const auto &burg : state.burgs) {
      if (!poi_in_state(burg.x, burg.y))
        continue;
      const int tx = static_cast<int>(burg.x) - crop_x;
      const int ty = static_cast<int>(burg.y) - crop_y;
      if (poi_grid.in_bounds(tx, ty)) {
        const uint16_t gid = poi_gid(poi_sprite_name(burg.group), tx, ty);
        if (gid != worldgen::k_empty_tile)
          poi_grid.at(tx, ty) = gid;
      }
    }

    for (const auto &marker : state.markers) {
      if (!poi_in_state(marker.x, marker.y))
        continue;
      const int tx = static_cast<int>(marker.x) - crop_x;
      const int ty = static_cast<int>(marker.y) - crop_y;
      if (poi_grid.in_bounds(tx, ty)) {
        const uint16_t gid = poi_gid(marker_sprite_name(marker.type), tx, ty);
        if (gid != worldgen::k_empty_tile)
          poi_grid.at(tx, ty) = gid;
      }
    }

    // ── Build state-mask overlay layer (when a state is selected) ───────
    // Marks tiles outside the state boundary with a distinct GID so the
    // user can see the state's territory in the exported tilemaps.
    worldgen::Grid<uint16_t> overlay_grid;
    const auto overlay_it = mapping.gids_by_name.find("overlay");
    const uint16_t outside_gid =
        (overlay_it != mapping.gids_by_name.end() && !overlay_it->second.empty()) ? overlay_it->second[0] : uint16_t{0};
    if (state.selected_state_idx >= 0) {
      overlay_grid.resize(crop_w, crop_h, worldgen::k_empty_tile);
      for (int ty = 0; ty < crop_h; ++ty) {
        for (int tx = 0; tx < crop_w; ++tx) {
          const int sx = crop_x + tx;
          const int sy = crop_y + ty;
          const bool outside =
              !state.state_grid.in_bounds(sx, sy) || state.state_grid.at(sx, sy) != state.selected_state_idx;
          if (outside && state.grid.in_bounds(sx, sy) && state.grid.at(sx, sy) != worldgen::TerrainType::Ocean &&
              state.grid.at(sx, sy) != worldgen::TerrainType::River)
            overlay_grid.at(tx, ty) = outside_gid;
        }
      }
    }

    // Determine chunk grid dimensions from the cropped grid.
    const int chunks_wide = (crop_w + chunk_size - 1) / chunk_size;
    const int chunks_tall = (crop_h + chunk_size - 1) / chunk_size;

    std::vector<std::string> written_chunks;

    for (int cy = 0; cy < chunks_tall; ++cy) {
      for (int cx = 0; cx < chunks_wide; ++cx) {
        try {
          worldgen::write_chunk(state.export_output_dir, cx, cy, ground_grid, elev_grid, feature_grid, mapping,
                                chunk_size, &poi_grid, state.selected_state_idx >= 0 ? &overlay_grid : nullptr);
        } catch (const std::exception &e) {
          return std::unexpected(e.what());
        }
        written_chunks.push_back(std::format("chunk_{}_{}.json", cx, cy));
      }
    }

    const int tiles_wide = (max_col >= min_col) ? (max_col - min_col + 1) : 0;
    const int tiles_tall = (max_row >= min_row) ? (max_row - min_row + 1) : 0;
    try {
      worldgen::write_manifest(state.export_output_dir, chunks_wide, chunks_tall, scale, chunk_size, written_chunks,
                               tiles_wide, tiles_tall);
    } catch (const std::exception &e) {
      return std::unexpected(e.what());
    }

    std::println("[Worldsmith] Exported {} chunks to '{}'", written_chunks.size(), state.export_output_dir);
    return {};
  }

} // namespace tools::worldedit
