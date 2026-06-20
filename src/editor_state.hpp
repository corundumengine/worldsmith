#pragma once
#include "azgaar_reader.hpp"
#include "layout.hpp"
#include "tool_texture.hpp"
#include "world_grid.hpp"
#include <algorithm>
#include <filesystem>
#include <string>
#include <vector>

namespace tools::worldedit {

  /// Which tool mode is active in the viewport.
  enum class EditMode {
    Terrain,     ///< Paint terrain / elevation.
    PlaceBurg,   ///< Click on the grid to place a new burg.
    PlaceMarker, ///< Click on the grid to place a new marker.
  };

  struct EditorState {
    // -- World data ----------------------------------------------------
    worldgen::WorldGrid grid;
    worldgen::Grid<float> elevation_grid; ///< Normalized elevation [0,1] per tile.
    worldgen::Grid<int> state_grid;       ///< State index per tile (-1 = unassigned).
    bool world_loaded = false;

    // -- POI data (imported from Azgaar or user-added) --------------------
    std::vector<worldgen::AzgaarBurg> burgs;
    std::vector<worldgen::AzgaarMarker> markers;
    std::vector<worldgen::AzgaarState> states; ///< Parsed from Azgaar JSON.

    // -- Viewport -------------------------------------------------------
    float camera_x = 0.f;          ///< Horizontal scroll offset in screen pixels.
    float camera_y = 0.f;          ///< Vertical scroll offset in screen pixels.
    int cell_px = CELL_PX_DEFAULT; ///< Pixels per cell (zoom level, range CELL_PX_MIN..CELL_PX_MAX).

    // -- Editing mode / placement -----------------------------------------
    EditMode edit_mode = EditMode::Terrain;
    int selected_burg_idx = -1;   ///< -1 = none selected.
    int selected_marker_idx = -1; ///< -1 = none selected.
    bool placing = false;         ///< True after user clicks "Add" and before grid click.

    // -- Painting --------------------------------------------------------
    worldgen::TerrainType selected_terrain = worldgen::TerrainType::Plains;
    float selected_elevation = 0.3f; ///< Elevation [0,1] to apply when painting terrain.
    int brush_radius = 0;            ///< 0=1x1, 1=3x3, 2=5x5, ...
    int hover_col = -1;
    int hover_row = -1;
    bool painting = false;

    // -- Panning ---------------------------------------------------------
    bool panning = false;
    int pan_anchor_x = 0;
    int pan_anchor_y = 0;
    float pan_start_cam_x = 0.f;
    float pan_start_cam_y = 0.f;

    // -- Session ---------------------------------------------------------
    std::filesystem::path session_path;
    bool dirty = false;

    // -- State selection --------------------------------------------------
    int selected_state_idx = -1; ///< -1 = no state selected (full world).

    // -- State bounding box (cached, recomputed on selection change) ---------
    int state_bbox_x = 0;
    int state_bbox_y = 0;
    int state_bbox_w = 0;
    int state_bbox_h = 0;

    // -- Crop / region export ---------------------------------------------
    int crop_x = 0; ///< Left tile coordinate of export region (0 = from world edge).
    int crop_y = 0; ///< Top tile coordinate of export region (0 = from world edge).
    int crop_w = 0; ///< Width in tiles (0 = full world width).
    int crop_h = 0; ///< Height in tiles (0 = full world height).

    // -- Export params ----------------------------------------------------
    std::string export_output_dir = "game/data/tilemaps/world";
    std::string export_mapping_path = "game/data/worldgen/terrain_mapping.json";
    std::string worldedit_mapping_path = "spritesheets/worldsmith_terrain_mapping.json";
    float export_scale = 1.f;
    int export_chunk_size = 128;

    // -- Action flags (set by render functions, consumed in main loop) ---------
    bool do_import_azgaar = false; ///< Load Azgaar JSON and rasterize.
    bool do_load_session = false;  ///< Load .wgrid session file.
    bool do_save_session = false;  ///< Save .wgrid session file.
    bool do_export = false;        ///< Export chunks to tilemaps.

    // -- Import params ----------------------------------------------------
    std::string azgaar_json_path;
    float import_scale = 1.f;

    // -- Dialog flags -------------------------------------------------------
    bool show_import_dialog = false; ///< Open the Import Azgaar dialog window.
    bool show_load_dialog = false;   ///< Open the Load Session dialog window.
    bool show_save_dialog = false;   ///< Open the Save Session dialog window.
    bool show_export_dialog = false; ///< Open the Export dialog window.

    // -- Status message ----------------------------------------------------
    std::string status_msg;

    // -- Overview mode -----------------------------------------------------
    tools::ToolTexture overview_tex{}; ///< 1-pixel-per-cell world map texture.
    bool overview_dirty = true;        ///< True when overview_tex needs rebuilding.
  };

  /// Recompute the cached state bounding box. Call when selected_state_idx changes.
  inline void recompute_state_bbox(EditorState &state) noexcept {
    if (state.selected_state_idx < 0 || !state.world_loaded) {
      state.state_bbox_x = state.state_bbox_y = state.state_bbox_w = state.state_bbox_h = 0;
      return;
    }
    int x = state.grid.width, y = state.grid.height, w = 0, h = 0;
    for (int ty = 0; ty < state.grid.height; ++ty) {
      for (int tx = 0; tx < state.grid.width; ++tx) {
        if (state.state_grid.in_bounds(tx, ty) && state.state_grid.at(tx, ty) == state.selected_state_idx) {
          x = std::min(x, tx);
          y = std::min(y, ty);
          w = std::max(w, tx + 1);
          h = std::max(h, ty + 1);
        }
      }
    }
    state.state_bbox_x = x;
    state.state_bbox_y = y;
    state.state_bbox_w = w - x;
    state.state_bbox_h = h - y;
  }

} // namespace tools::worldedit
