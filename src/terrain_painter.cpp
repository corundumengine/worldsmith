#include "terrain_painter.hpp"
#include "terrain_classify.hpp"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <format>
#include <fstream>
#include <nlohmann/json.hpp>
#include <print>
#include <queue>
#include <sstream>
#include <stdexcept>

using json = nlohmann::json;
namespace fs = std::filesystem;

namespace worldgen {

  namespace {

    // ── Sprite-sheet loader ───────────────────────────────────────────────────────

    int load_tile_count(const std::string &sheet_path) {
      std::ifstream f(sheet_path);
      if (!f)
        throw std::runtime_error(std::format("Cannot open sprite sheet: {}", sheet_path));
      json j = json::parse(f);
      const int cols = j.at("columns").get<int>();
      const int rows = j.at("rows").get<int>();
      return cols * rows;
    }

  } // namespace

  // Pick a GID from the mapping list for a given terrain type.
  // Uses a cheap positional hash so the same tile always gets the same variant.
  uint16_t pick_gid(const TerrainMapping &mapping, TerrainType type, int tx, int ty) noexcept {
    const auto it = mapping.gids.find(type);
    if (it == mapping.gids.end() || it->second.empty())
      return k_empty_tile;
    if (it->second.size() == 1)
      return it->second[0];
    const uint32_t h = hash2(tx, ty, 0x9e3779b9u);
    return it->second[h % it->second.size()];
  }

  // ── Public API ────────────────────────────────────────────────────────────────

  std::expected<TerrainMapping, std::string> load_terrain_mapping(const std::string &mapping_path,
                                                                  const std::string &project_root) {
    std::ifstream f(mapping_path);
    if (!f)
      return std::unexpected(std::format("Cannot open terrain mapping: {}", mapping_path));

    json j;
    try {
      j = json::parse(f);
    } catch (const json::exception &e) {
      return std::unexpected(std::format("Terrain mapping parse error: {}", e.what()));
    }

    TerrainMapping mapping;

    // Load tilesets in order and compute first_gid values.
    if (!j.contains("tilesets") || !j["tilesets"].is_array())
      return std::unexpected("terrain_mapping.json missing 'tilesets' array");

    uint16_t next_gid = 0;
    std::unordered_map<std::string, std::string> tileset_ids; // source path → sheet ID
    for (const auto &src : j["tilesets"]) {
      TilesetEntry entry;
      entry.source = src.get<std::string>();
      entry.first_gid = next_gid;

      const std::string sheet_path = (fs::path(project_root) / entry.source).string();
      try {
        entry.tile_count = load_tile_count(sheet_path);
      } catch (const std::exception &e) {
        return std::unexpected(e.what());
      }

      // Read optional "id" from the tileset JSON for ID-based lookup.
      std::ifstream tf(sheet_path);
      if (tf) {
        try {
          const json tj = json::parse(tf);
          const auto id_it = tj.find("id");
          if (id_it != tj.end() && id_it->is_string())
            tileset_ids[entry.source] = id_it->get<std::string>();
        } catch (...) {
        }
      }

      next_gid = static_cast<uint16_t>(next_gid + static_cast<uint16_t>(entry.tile_count));
      mapping.tilesets.push_back(std::move(entry));
    }

    // Build lookup: filename → first_gid and sheet ID → first_gid.
    std::unordered_map<std::string, uint16_t> sheet_gids;
    std::unordered_map<std::string, uint16_t> sheet_gids_by_id;
    for (const auto &ts : mapping.tilesets) {
      const auto key = fs::path(ts.source).filename().string();
      sheet_gids[key] = ts.first_gid;
      const auto it = tileset_ids.find(ts.source);
      if (it != tileset_ids.end())
        sheet_gids_by_id[it->second] = ts.first_gid;
    }

    // Resolve terrain type entries.
    if (!j.contains("terrain") || !j["terrain"].is_object())
      return std::unexpected("terrain_mapping.json missing 'terrain' object");

    static const std::unordered_map<std::string, TerrainType> k_name_to_type = {
        {"ocean", TerrainType::Ocean},   {"beach", TerrainType::Beach},         {"plains", TerrainType::Plains},
        {"hills", TerrainType::Hills},   {"mountains", TerrainType::Mountains}, {"forest", TerrainType::Forest},
        {"desert", TerrainType::Desert}, {"tundra", TerrainType::Tundra},       {"river", TerrainType::River},
        {"road", TerrainType::Road},
    };

    for (const auto &[name, entry] : j["terrain"].items()) {
      const std::string raw = entry.at("sheet").get<std::string>();
      uint16_t first_gid;
      // Try exact match (sheet ID), fall back to filename-based match.
      const auto id_it = sheet_gids_by_id.find(raw);
      if (id_it != sheet_gids_by_id.end()) {
        first_gid = id_it->second;
      } else {
        const std::string sheet = fs::path(raw).filename().string();
        const auto file_it = sheet_gids.find(sheet);
        if (file_it == sheet_gids.end())
          return std::unexpected(std::format("Terrain '{}' references sheet '{}' not in tilesets list", name, raw));
        first_gid = file_it->second;
      }

      // Accept either "local_id": N  or  "local_ids": [N, M, ...]
      std::vector<uint16_t> gids;
      if (entry.contains("local_ids") && entry["local_ids"].is_array()) {
        for (const auto &lid : entry["local_ids"])
          gids.push_back(static_cast<uint16_t>(first_gid + static_cast<uint16_t>(lid.get<int>())));
      } else {
        gids.push_back(static_cast<uint16_t>(first_gid + static_cast<uint16_t>(entry.at("local_id").get<int>())));
      }
      if (!gids.empty()) {
        // Map by name for elevation-based lookup.
        mapping.gids_by_name[name] = gids;

        // Also map by TerrainType enum if it's a known type.
        const auto type_it = k_name_to_type.find(name);
        if (type_it != k_name_to_type.end())
          mapping.gids[type_it->second] = gids;
      }
    }

    return mapping;
  }

  ChunkXY azgaar_to_chunk(float ax, float ay, float scale_factor, int chunk_size) noexcept {
    const int tile_x = static_cast<int>(ax * scale_factor);
    const int tile_y = static_cast<int>(ay * scale_factor);
    return {tile_x / chunk_size, tile_y / chunk_size};
  }

  void paint_ground(Grid<uint16_t> &gid_grid, Grid<uint8_t> &elev_grid, const AzgaarWorld &world, float scale_factor,
                    const TerrainMapping &mapping) {
    const int tiles_wide = static_cast<int>(static_cast<float>(world.info.width) * scale_factor);
    const int tiles_tall = static_cast<int>(static_cast<float>(world.info.height) * scale_factor);
    gid_grid.resize(tiles_wide, tiles_tall, k_empty_tile);
    elev_grid.resize(tiles_wide, tiles_tall, 0);

    if (world.cells.has_value() && !world.cells->h.empty() && !world.cells->x.empty()) {
      // Full JSON path: rasterise Voronoi cells via multi-source BFS.
      // Seeding from every cell centroid and flood-filling outward ensures each tile
      // is claimed by the nearest centroid, not just the single centroid pixel.
      const auto &cells = *world.cells;
      const std::size_t n = cells.x.size();
      const int area = tiles_wide * tiles_tall;

      std::vector<int32_t> cell_idx(static_cast<std::size_t>(area), -1);
      auto flat = [&](int tx, int ty) noexcept { return ty * tiles_wide + tx; };

      std::queue<std::pair<int, int>> q;
      for (std::size_t idx = 0; idx < n; ++idx) {
        const int tx = static_cast<int>(cells.x[idx] * scale_factor);
        const int ty = static_cast<int>(cells.y[idx] * scale_factor);
        if (tx < 0 || tx >= tiles_wide || ty < 0 || ty >= tiles_tall)
          continue;
        if (cell_idx[flat(tx, ty)] == -1) {
          cell_idx[flat(tx, ty)] = static_cast<int32_t>(idx);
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

      for (int ty2 = 0; ty2 < tiles_tall; ++ty2) {
        for (int tx2 = 0; tx2 < tiles_wide; ++tx2) {
          const int32_t cidx = cell_idx[flat(tx2, ty2)];
          TerrainType terrain = TerrainType::Ocean;
          int elevation = 0;
          if (cidx >= 0) {
            elevation = static_cast<int>(cells.h[static_cast<std::size_t>(cidx)]);
            const float h_norm = elevation / 100.f;
            const int biome_id =
                cells.biome.empty() ? -1 : static_cast<int>(cells.biome[static_cast<std::size_t>(cidx)]);
            terrain = biome_to_terrain(biome_id, h_norm);
          }
          gid_grid.at(tx2, ty2) = pick_gid(mapping, terrain, tx2, ty2);
          elev_grid.at(tx2, ty2) = static_cast<uint8_t>(std::clamp(elevation, 0, 255));
        }
      }
    }
  }

  void paint_features(Grid<uint16_t> &feature_grid, const AzgaarWorld &world, float scale_factor,
                      const TerrainMapping &mapping) {
    feature_grid.resize(feature_grid.width, feature_grid.height, k_empty_tile);

    const bool has_road = mapping.gids.contains(TerrainType::Road);
    const bool has_river = mapping.gids.contains(TerrainType::River);
    const bool has_plains = mapping.gids.contains(TerrainType::Plains);
    const bool has_mountain = mapping.gids.contains(TerrainType::Mountains);

    // Routes — exact x,y waypoints; works in both minimal and full JSON.
    if (has_road) {
      for (const auto &route : world.routes) {
        if (route.group != "roads" && route.group != "trails")
          continue;
        for (const auto &pt : route.points) {
          const int tx = static_cast<int>(pt[0] * scale_factor);
          const int ty = static_cast<int>(pt[1] * scale_factor);
          if (feature_grid.in_bounds(tx, ty))
            feature_grid.at(tx, ty) = pick_gid(mapping, TerrainType::Road, tx, ty);
        }
      }
    }

    // Burgs — exact x,y; works in both paths.
    // Use a 3×3 footprint so settlements are visible at world scale.
    if (has_plains) {
      for (const auto &burg : world.burgs) {
        const int tx = static_cast<int>(burg.x * scale_factor);
        const int ty = static_cast<int>(burg.y * scale_factor);
        for (int dy = -1; dy <= 1; ++dy)
          for (int dx = -1; dx <= 1; ++dx)
            if (feature_grid.in_bounds(tx + dx, ty + dy))
              feature_grid.at(tx + dx, ty + dy) = pick_gid(mapping, TerrainType::Plains, tx + dx, ty + dy);
      }
    }

    // Markers — exact x,y; works in both paths.
    // Mountains marker → mountain tile, others left as-is (terrain painter handles base).
    if (has_mountain) {
      for (const auto &marker : world.markers) {
        const int tx = static_cast<int>(marker.x * scale_factor);
        const int ty = static_cast<int>(marker.y * scale_factor);
        if (!feature_grid.in_bounds(tx, ty))
          continue;
        if (marker.type == "volcanoes" || marker.type == "mountains")
          feature_grid.at(tx, ty) = pick_gid(mapping, TerrainType::Mountains, tx, ty);
      }
    }

    // Rivers — full JSON path only (need cell centroids to project cell indices).
    if (has_river && world.cells.has_value() && !world.cells->x.empty()) {
      for (const auto &river : world.rivers) {
        for (const int cell_idx : river.cells) {
          if (cell_idx < 0 || static_cast<std::size_t>(cell_idx) >= world.cells->x.size())
            continue;
          const int tx = static_cast<int>(world.cells->x[static_cast<std::size_t>(cell_idx)] * scale_factor);
          const int ty = static_cast<int>(world.cells->y[static_cast<std::size_t>(cell_idx)] * scale_factor);
          if (feature_grid.in_bounds(tx, ty))
            feature_grid.at(tx, ty) = pick_gid(mapping, TerrainType::River, tx, ty);
        }
      }
    }
  }

  void write_chunk(const std::string &output_dir, int cx, int cy, const Grid<uint16_t> &ground_grid,
                   const Grid<uint8_t> &elev_grid, const Grid<uint16_t> &feature_grid, const TerrainMapping &mapping,
                   int chunk_size, const Grid<uint16_t> *poi_grid, const Grid<uint16_t> *overlay_grid) {
    const int tile_x0 = cx * chunk_size;
    const int tile_y0 = cy * chunk_size;

    // Build tilesets block.
    json tilesets_j = json::array();
    for (const auto &ts : mapping.tilesets) {
      tilesets_j.push_back({{"first_gid", ts.first_gid}, {"source", ts.source}});
    }

    // Dense tile layer — every cell specified as comma-separated GID strings per row.
    auto make_tile_layer = [&](const std::string &name, const Grid<uint16_t> &grid) -> json {
      json rows = json::array();
      for (int row = 0; row < chunk_size; ++row) {
        std::ostringstream oss;
        for (int col = 0; col < chunk_size; ++col) {
          const int gx = tile_x0 + col;
          const int gy = tile_y0 + row;
          const uint16_t gid = grid.in_bounds(gx, gy) ? grid.at(gx, gy) : k_empty_tile;
          if (col > 0)
            oss << ',';
          oss << static_cast<unsigned>(gid);
        }
        rows.push_back(oss.str());
      }
      return json{{"name", name}, {"tiles", rows}};
    };

    // Sparse object layer — only non-empty cells listed as {col, row, id}.
    auto make_object_layer = [&](const std::string &name, const Grid<uint16_t> &grid, int z_index) -> json {
      json objects = json::array();
      for (int row = 0; row < chunk_size; ++row) {
        for (int col = 0; col < chunk_size; ++col) {
          const int gx = tile_x0 + col;
          const int gy = tile_y0 + row;
          const uint16_t gid = grid.in_bounds(gx, gy) ? grid.at(gx, gy) : k_empty_tile;
          if (gid != k_empty_tile)
            objects.push_back({{"col", col}, {"row", row}, {"id", static_cast<int>(gid)}});
        }
      }
      json layer{{"name", name}, {"objects", objects}};
      if (z_index != 0)
        layer["z_index"] = z_index;
      return layer;
    };

    // Build elevation rows (same format as tiles: comma-separated per row).
    auto make_elevation_data = [&]() -> json {
      json elev_rows = json::array();
      for (int row = 0; row < chunk_size; ++row) {
        std::ostringstream oss;
        for (int col = 0; col < chunk_size; ++col) {
          const int gx = tile_x0 + col;
          const int gy = tile_y0 + row;
          const uint8_t elev = elev_grid.in_bounds(gx, gy) ? elev_grid.at(gx, gy) : 0;
          if (col > 0)
            oss << ',';
          oss << static_cast<int>(elev);
        }
        elev_rows.push_back(oss.str());
      }
      return elev_rows;
    };

    json tilemap;
    tilemap["id"] = std::format("chunk_{}_{}", cx, cy);
    tilemap["width"] = chunk_size;
    tilemap["height"] = chunk_size;
    tilemap["tilesets"] = tilesets_j;

    // Create ground layer with elevation data attached.
    auto ground_layer = make_tile_layer("ground", ground_grid);
    ground_layer["elevation"] = make_elevation_data();
    tilemap["layers"] = json::array({ground_layer, make_object_layer("features", feature_grid, 0)});

    if (poi_grid) {
      tilemap["layers"].push_back(make_object_layer("poi", *poi_grid, 1));
    }
    if (overlay_grid) {
      tilemap["layers"].push_back(make_object_layer("overlay", *overlay_grid, 2));
    }

    tilemap["collisions"] = json::array();
    tilemap["collision_triangles"] = json::array();

    const fs::path out_path = fs::path(output_dir) / std::format("chunk_{}_{}.json", cx, cy);
    std::ofstream of(out_path);
    if (!of)
      throw std::runtime_error(std::format("Cannot write chunk file: {}", out_path.string()));
    of << tilemap.dump(2);
  }

  void write_manifest(const std::string &output_dir, int chunks_wide, int chunks_tall, float scale_factor,
                      int chunk_size, const std::vector<std::string> &chunks, int tiles_wide, int tiles_tall) {
    json chunks_j = json::array();
    for (const auto &name : chunks)
      chunks_j.push_back(name);

    json manifest;
    manifest["chunks_wide"] = chunks_wide;
    manifest["chunks_tall"] = chunks_tall;
    manifest["chunk_size"] = chunk_size;
    manifest["scale_factor"] = scale_factor;
    manifest["chunks"] = chunks_j;
    if (tiles_wide > 0)
      manifest["tiles_wide"] = tiles_wide;
    if (tiles_tall > 0)
      manifest["tiles_tall"] = tiles_tall;

    const fs::path out_path = fs::path(output_dir) / "manifest.json";
    std::ofstream of(out_path);
    if (!of)
      throw std::runtime_error(std::format("Cannot write manifest: {}", out_path.string()));
    of << manifest.dump(2);
  }

} // namespace worldgen
