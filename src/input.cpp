#include "input.hpp"
#include "coords.hpp"
#include "layout.hpp"
#include <algorithm>
#include <imgui.h>

namespace tools::worldedit {

  namespace {

    void clamp_camera(EditorState &state) noexcept {
      if (!state.world_loaded)
        return;
      const float max_x = static_cast<float>(state.grid.width * state.cell_px - CANVAS_W);
      const float max_y = static_cast<float>(state.grid.height * state.cell_px - CANVAS_H);
      state.camera_x = std::clamp(state.camera_x, 0.f, std::max(0.f, max_x));
      state.camera_y = std::clamp(state.camera_y, 0.f, std::max(0.f, max_y));
    }

    void paint_at(EditorState &state, int col, int row) noexcept {
      if (!state.world_loaded)
        return;
      const int r = state.brush_radius;
      for (int dy = -r; dy <= r; ++dy) {
        for (int dx = -r; dx <= r; ++dx) {
          const int c = col + dx;
          const int rr = row + dy;
          if (state.grid.in_bounds(c, rr)) {
            state.grid.at(c, rr) = state.selected_terrain;
            if (state.elevation_grid.in_bounds(c, rr))
              state.elevation_grid.at(c, rr) = state.selected_elevation;
            state.dirty = true;
          }
        }
      }
    }

    void zoom_to_cursor(EditorState &state, int mx, int my, int new_cell_px) noexcept {
      const float old_cell = static_cast<float>(state.cell_px);
      const float new_cell = static_cast<float>(new_cell_px);
      const float col_f = (static_cast<float>(mx) + state.camera_x) / old_cell;
      const float row_f = (static_cast<float>(my) + state.camera_y) / old_cell;
      state.cell_px = new_cell_px;
      state.camera_x = col_f * new_cell - static_cast<float>(mx);
      state.camera_y = row_f * new_cell - static_cast<float>(my);
      clamp_camera(state);
    }

  } // namespace

  void handle_input(EditorState &state, bool &running) {
    const ImGuiIO &io = ImGui::GetIO();
    const int mx = static_cast<int>(io.MousePos.x);
    const int my = static_cast<int>(io.MousePos.y);
    const bool over_canvas = mx >= 0 && mx < CANVAS_W && my >= 0 && my < CANVAS_H;

    // ── Keyboard ──────────────────────────────────────────────────────────────
    if (!io.WantCaptureKeyboard) {
      if (ImGui::IsKeyPressed(ImGuiKey_Escape) || ImGui::IsKeyPressed(ImGuiKey_Q))
        running = false;

      if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_S))
        state.do_save_session = true;

      if (state.world_loaded) {
        const float step = static_cast<float>(state.cell_px * 8);
        if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow) || ImGui::IsKeyPressed(ImGuiKey_A))
          state.camera_x -= step;
        if (ImGui::IsKeyPressed(ImGuiKey_RightArrow) || ImGui::IsKeyPressed(ImGuiKey_D))
          state.camera_x += step;
        if (ImGui::IsKeyPressed(ImGuiKey_UpArrow) || ImGui::IsKeyPressed(ImGuiKey_W))
          state.camera_y -= step;
        if (ImGui::IsKeyPressed(ImGuiKey_DownArrow) || (ImGui::IsKeyPressed(ImGuiKey_S) && !io.KeyCtrl))
          state.camera_y += step;
        clamp_camera(state);
      }
    }

    // ── Middle mouse pan ──────────────────────────────────────────────────────
    if (ImGui::IsMouseClicked(ImGuiMouseButton_Middle) && over_canvas) {
      state.panning = true;
      state.pan_anchor_x = mx;
      state.pan_anchor_y = my;
      state.pan_start_cam_x = state.camera_x;
      state.pan_start_cam_y = state.camera_y;
    }
    if (ImGui::IsMouseReleased(ImGuiMouseButton_Middle))
      state.panning = false;

    if (state.panning) {
      state.camera_x = state.pan_start_cam_x - static_cast<float>(mx - state.pan_anchor_x);
      state.camera_y = state.pan_start_cam_y - static_cast<float>(my - state.pan_anchor_y);
      clamp_camera(state);
    }

    // ── Left mouse: place burg/marker or paint terrain ────────────────────────
    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && over_canvas && !ImGui::IsAnyItemActive() &&
        state.cell_px >= CELL_PX_OVERVIEW_THRESHOLD) {
      if (state.placing && state.hover_col >= 0 && state.hover_row >= 0) {
        // Place a new burg or marker at the hovered cell.
        if (state.edit_mode == EditMode::PlaceBurg) {
          worldgen::AzgaarBurg burg;
          burg.x = static_cast<float>(state.hover_col);
          burg.y = static_cast<float>(state.hover_row);
          burg.name = "New Burg";
          burg.type = "Generic";
          burg.group = "town";
          burg.population = 1.f;
          state.burgs.push_back(std::move(burg));
          state.selected_burg_idx = static_cast<int>(state.burgs.size()) - 1;
        } else if (state.edit_mode == EditMode::PlaceMarker) {
          worldgen::AzgaarMarker marker;
          marker.x = static_cast<float>(state.hover_col);
          marker.y = static_cast<float>(state.hover_row);
          marker.type = "ruins";
          state.markers.push_back(std::move(marker));
          state.selected_marker_idx = static_cast<int>(state.markers.size()) - 1;
        }
        state.dirty = true;
        state.placing = false;
        state.edit_mode = EditMode::Terrain;
      } else {
        state.painting = true;
      }
    }
    if (ImGui::IsMouseReleased(ImGuiMouseButton_Left))
      state.painting = false;

    // ── Hover + paint update ──────────────────────────────────────────────────
    if (state.world_loaded) {
      const auto cell = screen_to_cell(mx, my, 0, 0, CANVAS_W, CANVAS_H, state.camera_x, state.camera_y, state.cell_px,
                                       state.grid.width, state.grid.height);
      state.hover_col = cell ? cell->col : -1;
      state.hover_row = cell ? cell->row : -1;

      if (state.painting && cell) {
        paint_at(state, cell->col, cell->row);
        state.overview_dirty = true;
      }
    } else {
      state.hover_col = -1;
      state.hover_row = -1;
    }

    // ── Scroll wheel zoom ─────────────────────────────────────────────────────
    if (over_canvas && io.MouseWheel != 0.f && state.world_loaded && !state.panning) {
      const int delta = io.MouseWheel > 0.f ? 1 : -1;
      const int new_px = std::clamp(state.cell_px + delta, CELL_PX_MIN, CELL_PX_MAX);
      if (new_px != state.cell_px)
        zoom_to_cursor(state, mx, my, new_px);
    }
  }

} // namespace tools::worldedit
