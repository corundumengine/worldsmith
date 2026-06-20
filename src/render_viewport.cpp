#include "render_viewport.hpp"
#include "layout.hpp"
#include "tool_app.hpp"
#include "tool_texture.hpp"
#include <algorithm>
#include <format>
#include <imgui.h>
#include <vector>

namespace tools::worldedit {

  static ImU32 to_grayscale(ImU32 color) noexcept {
    const uint8_t r = (color >> 0) & 0xFF;
    const uint8_t g = (color >> 8) & 0xFF;
    const uint8_t b = (color >> 16) & 0xFF;
    const uint8_t luma = static_cast<uint8_t>(0.299f * r + 0.587f * g + 0.114f * b);
    return IM_COL32(luma, luma, luma, 255);
  }

  static bool is_outside_selected_state(const EditorState &state, int col, int row) noexcept {
    return state.selected_state_idx >= 0 && state.state_grid.in_bounds(col, row) &&
           state.state_grid.at(col, row) != state.selected_state_idx;
  }

  // Elevation-based color mapping for worldedit placeholder sprites.
  // Returns a color based on terrain type and normalized elevation [0,1].
  static ImU32 elevation_color(worldgen::TerrainType type, float elev) noexcept {
    // Base colors per terrain type (same as k_terrain_color).
    constexpr std::array<ImU32, 9> k_base = {
        IM_COL32(30, 80, 160, 255),   // Ocean
        IM_COL32(220, 200, 120, 255), // Beach
        IM_COL32(80, 160, 60, 255),   // Plains
        IM_COL32(110, 150, 60, 255),  // Hills
        IM_COL32(160, 140, 120, 255), // Mountains
        IM_COL32(30, 100, 40, 255),   // Forest
        IM_COL32(220, 180, 60, 255),  // Desert
        IM_COL32(200, 220, 240, 255), // Tundra
        IM_COL32(60, 160, 210, 255),  // River
    };
    const int idx = static_cast<int>(type);
    if (idx < 0 || idx >= 9)
      return IM_COL32(100, 100, 100, 255);

    // For ocean, ignore elevation — use fixed color.
    if (type == worldgen::TerrainType::Ocean)
      return k_base[idx];

    // Brighten/darken based on elevation: lower = darker, higher = brighter.
    const ImU32 base = k_base[idx];
    const float t = elev;                // 0..1
    const float scale = 0.6f + 0.8f * t; // range [0.6, 1.4]
    const uint8_t r = static_cast<uint8_t>(std::min(255, static_cast<int>(((base >> 0) & 0xFF) * scale)));
    const uint8_t g = static_cast<uint8_t>(std::min(255, static_cast<int>(((base >> 8) & 0xFF) * scale)));
    const uint8_t b = static_cast<uint8_t>(std::min(255, static_cast<int>(((base >> 16) & 0xFF) * scale)));
    return IM_COL32(r, g, b, 255);
  }

  namespace {

    void rebuild_overview_texture(tools::ToolApp &app, EditorState &state) {
      if (state.overview_tex.id != 0)
        tools::destroy_tool_texture(app, state.overview_tex);

      const int w = state.grid.width;
      const int h = state.grid.height;
      std::vector<uint32_t> pixels(static_cast<size_t>(w) * h);
      for (int row = 0; row < h; ++row) {
        for (int col = 0; col < w; ++col) {
          const auto type = state.grid.at(col, row);
          const float elev = state.elevation_grid.in_bounds(col, row) ? state.elevation_grid.at(col, row) : 0.f;
          ImU32 color = elevation_color(type, elev);
          if (is_outside_selected_state(state, col, row))
            color = to_grayscale(color);
          pixels[static_cast<size_t>(row * w + col)] = color;
        }
      }

      state.overview_tex = app.create_texture(static_cast<unsigned>(w), static_cast<unsigned>(h), pixels.data());
      state.overview_dirty = false;
    }

  } // namespace

  void render_viewport(tools::ToolApp &app, tools::CanvasContext ctx, EditorState &state, const FontHandles &fonts) {
    ImDrawList *dl = ctx.dl;
    const ImVec2 &origin = ctx.origin;

    // Dark background
    dl->AddRectFilled(origin, {origin.x + CANVAS_W, origin.y + CANVAS_H}, IM_COL32(20, 20, 20, 255));

    if (!state.world_loaded) {
      const char *msg = "Load an Azgaar JSON or .wgrid session to begin";
      const ImVec2 text_size = ImGui::CalcTextSize(msg);
      const ImVec2 text_pos{origin.x + (CANVAS_W - text_size.x) * 0.5f, origin.y + (CANVAS_H - text_size.y) * 0.5f};
      dl->AddText(text_pos, IM_COL32(120, 120, 120, 255), msg);
      return;
    }

    const int cell_px = state.cell_px;
    const float cam_x = state.camera_x;
    const float cam_y = state.camera_y;

    // ── Overview mode: CPU-rasterized texture, read-only ──────────────────────
    if (cell_px < CELL_PX_OVERVIEW_THRESHOLD) {
      if (state.overview_dirty)
        rebuild_overview_texture(app, state);

      const float world_px_w = static_cast<float>(state.grid.width * cell_px);
      const float world_px_h = static_cast<float>(state.grid.height * cell_px);
      const ImVec2 uv0{cam_x / world_px_w, cam_y / world_px_h};
      const ImVec2 uv1{(cam_x + CANVAS_W) / world_px_w, (cam_y + CANVAS_H) / world_px_h};
      dl->AddImage(tools::tex_id(app, state.overview_tex), origin, {origin.x + CANVAS_W, origin.y + CANVAS_H}, uv0,
                   uv1);

      if (state.hover_col >= 0 && state.hover_row >= 0) {
        const float ox = origin.x - cam_x;
        const float oy = origin.y - cam_y;
        const float hpx = static_cast<float>(cell_px);
        const float hx = ox + static_cast<float>(state.hover_col * cell_px);
        const float hy = oy + static_cast<float>(state.hover_row * cell_px);
        dl->AddRect({hx, hy}, {hx + hpx, hy + hpx}, IM_COL32(255, 255, 255, 200), 0.f, 0, 1.5f);
      }
      return;
    }

    // ── Normal edit mode ──────────────────────────────────────────────────────

    // Screen position of tile (0,0).
    const float ox = origin.x - cam_x;
    const float oy = origin.y - cam_y;

    // Visible cell range (add 1 tile padding to avoid edge pop-in).
    const int first_col = std::max(0, static_cast<int>(cam_x) / cell_px);
    const int first_row = std::max(0, static_cast<int>(cam_y) / cell_px);
    const int last_col = std::min(state.grid.width, first_col + CANVAS_W / cell_px + 2);
    const int last_row = std::min(state.grid.height, first_row + CANVAS_H / cell_px + 2);

    const float font_sz = static_cast<float>(cell_px);
    const bool draw_text = (cell_px >= 6);

    for (int row = first_row; row < last_row; ++row) {
      for (int col = first_col; col < last_col; ++col) {
        const auto t = state.grid.at(col, row);
        const float elev = state.elevation_grid.in_bounds(col, row) ? state.elevation_grid.at(col, row) : 0.f;
        ImU32 color = elevation_color(t, elev);
        if (is_outside_selected_state(state, col, row))
          color = to_grayscale(color);
        const float sx = ox + static_cast<float>(col * cell_px);
        const float sy = oy + static_cast<float>(row * cell_px);
        const ImVec2 p0{sx, sy};
        const ImVec2 p1{sx + static_cast<float>(cell_px), sy + static_cast<float>(cell_px)};
        dl->AddRectFilled(p0, p1, color);
        if (draw_text) {
          const int idx = static_cast<int>(t);
          const char ch = k_terrain_char[idx];
          dl->AddText(fonts.mono, font_sz, p0, IM_COL32(255, 255, 255, 180), &ch, &ch + 1);
        }
      }
    }

    // ── Render burgs ────────────────────────────────────────────────────────
    if (draw_text && !state.burgs.empty()) {
      const float dot_r = std::max(3.f, static_cast<float>(cell_px) * 0.15f);
      for (std::size_t i = 0; i < state.burgs.size(); ++i) {
        const auto &b = state.burgs[i];
        const float bx = ox + b.x * static_cast<float>(cell_px);
        const float by = oy + b.y * static_cast<float>(cell_px);
        // Only draw if visible.
        if (bx + dot_r < origin.x || bx - dot_r > origin.x + CANVAS_W || by + dot_r < origin.y ||
            by - dot_r > origin.y + CANVAS_H)
          continue;

        // Color by group.
        ImU32 col = IM_COL32(200, 200, 200, 255);
        if (b.group == "capital")
          col = IM_COL32(255, 215, 0, 230);
        else if (b.group == "city")
          col = IM_COL32(255, 255, 255, 220);
        else if (b.group == "town")
          col = IM_COL32(180, 220, 255, 220);
        else if (b.group == "village")
          col = IM_COL32(180, 140, 100, 220);
        else if (b.group == "fort")
          col = IM_COL32(255, 80, 80, 220);

        const bool sel = (static_cast<int>(i) == state.selected_burg_idx);
        dl->AddCircleFilled({bx, by}, sel ? dot_r + 2.f : dot_r, col);
        if (sel)
          dl->AddCircle({bx, by}, dot_r + 3.f, IM_COL32(255, 255, 255, 255), 0, 2.f);

        // Label (large enough zoom).
        if (cell_px >= 8 && !b.name.empty()) {
          thread_local std::string label_buf;
          label_buf = b.group.empty() ? b.name : std::format("{} ({})", b.name, b.group);
          dl->AddText(fonts.mono, font_sz * 0.5f, {bx + dot_r + 2.f, by - 4.f}, col, label_buf.c_str());
        }
      }
    }

    // ── Render markers ──────────────────────────────────────────────────────
    if (draw_text && !state.markers.empty()) {
      const float dot_r = std::max(2.f, static_cast<float>(cell_px) * 0.1f);
      for (std::size_t i = 0; i < state.markers.size(); ++i) {
        const auto &m = state.markers[i];
        const float mx = ox + m.x * static_cast<float>(cell_px);
        const float my = oy + m.y * static_cast<float>(cell_px);
        if (mx + dot_r < origin.x || mx - dot_r > origin.x + CANVAS_W || my + dot_r < origin.y ||
            my - dot_r > origin.y + CANVAS_H)
          continue;

        // Deterministic color from type string.
        uint32_t h = std::hash<std::string>{}(m.type);
        const ImU32 col = IM_COL32((h >> 0) & 0xFF, (h >> 8) & 0xFF, (h >> 16) & 0xFF, 200);
        const bool sel = (static_cast<int>(i) == state.selected_marker_idx);
        dl->AddRectFilled({mx - dot_r, my - dot_r}, {mx + dot_r, my + dot_r}, col);
        if (sel)
          dl->AddRect({mx - dot_r - 2.f, my - dot_r - 2.f}, {mx + dot_r + 2.f, my + dot_r + 2.f},
                      IM_COL32(255, 255, 255, 255), 0.f, 0, 2.f);

        if (cell_px >= 8) {
          dl->AddText(fonts.mono, font_sz * 0.4f, {mx + dot_r + 2.f, my - 3.f}, col, m.type.c_str());
        }
      }
    }

    // ── Placement preview ───────────────────────────────────────────────────
    if (state.placing && state.hover_col >= 0 && state.hover_row >= 0) {
      const float px = ox + static_cast<float>(state.hover_col * cell_px);
      const float py = oy + static_cast<float>(state.hover_row * cell_px);
      const float pp = static_cast<float>(cell_px);
      ImU32 place_col = IM_COL32(0, 255, 100, 180);
      if (state.edit_mode == EditMode::PlaceMarker)
        place_col = IM_COL32(100, 200, 255, 180);
      dl->AddRect({px - 2.f, py - 2.f}, {px + pp + 2.f, py + pp + 2.f}, place_col, 0.f, 0, 2.5f);
      dl->AddText({px, py - pp * 0.5f}, place_col,
                  state.edit_mode == EditMode::PlaceBurg ? "Place Burg" : "Place Marker");
      // Crosshair
      dl->AddLine({px + pp * 0.5f, py}, {px + pp * 0.5f, py + pp}, IM_COL32(255, 255, 255, 80));
      dl->AddLine({px, py + pp * 0.5f}, {px + pp, py + pp * 0.5f}, IM_COL32(255, 255, 255, 80));
    }

    // ── Crop region overlay ───────────────────────────────────────────
    {
      int crop_x, crop_y, crop_w, crop_h;
      if (state.selected_state_idx >= 0) {
        crop_x = state.state_bbox_x;
        crop_y = state.state_bbox_y;
        crop_w = state.state_bbox_w;
        crop_h = state.state_bbox_h;
      } else if (state.crop_w > 0 && state.crop_h > 0) {
        crop_x = state.crop_x;
        crop_y = state.crop_y;
        crop_w = state.crop_w;
        crop_h = state.crop_h;
      } else {
        crop_x = crop_y = crop_w = crop_h = 0;
      }

      if (crop_w > 0 && crop_h > 0) {
        const float c_ox = origin.x - cam_x;
        const float c_oy = origin.y - cam_y;
        const float c_left = c_ox + static_cast<float>(crop_x * cell_px);
        const float c_top = c_oy + static_cast<float>(crop_y * cell_px);
        const float c_right = c_ox + static_cast<float>((crop_x + crop_w) * cell_px);
        const float c_bot = c_oy + static_cast<float>((crop_y + crop_h) * cell_px);
        const ImVec2 c0{std::max(origin.x, c_left), std::max(origin.y, c_top)};
        const ImVec2 c1{std::min(origin.x + CANVAS_W, c_right), std::min(origin.y + CANVAS_H, c_bot)};
        dl->AddRect(c0, c1, IM_COL32(255, 200, 50, 220), 0.f, 0, 2.5f);
      }
    }

    // Hover highlight
    if (state.hover_col >= 0 && state.hover_row >= 0) {
      const float hx = ox + static_cast<float>(state.hover_col * cell_px);
      const float hy = oy + static_cast<float>(state.hover_row * cell_px);
      const float hpx = static_cast<float>(cell_px);

      // Show brush footprint
      const int r = state.brush_radius;
      for (int dy = -r; dy <= r; ++dy) {
        for (int dx = -r; dx <= r; ++dx) {
          const int bc = state.hover_col + dx;
          const int br = state.hover_row + dy;
          if (!state.grid.in_bounds(bc, br))
            continue;
          const float bx = ox + static_cast<float>(bc * cell_px);
          const float by = oy + static_cast<float>(br * cell_px);
          dl->AddRect({bx, by}, {bx + hpx, by + hpx}, IM_COL32(255, 255, 255, 160), 0.f, 0, 1.5f);
        }
      }
      // Bright highlight on the exact hover cell
      dl->AddRect({hx, hy}, {hx + hpx, hy + hpx}, IM_COL32(255, 255, 255, 255), 0.f, 0, 2.f);

      // Show elevation tooltip
      if (state.grid.in_bounds(state.hover_col, state.hover_row)) {
        const float elev_val = state.elevation_grid.in_bounds(state.hover_col, state.hover_row)
                                   ? state.elevation_grid.at(state.hover_col, state.hover_row)
                                   : 0.f;
        const int idx = static_cast<int>(state.grid.at(state.hover_col, state.hover_row));
        char tooltip[128];
        std::snprintf(tooltip, sizeof(tooltip), "%s, elev: %.2f (%d%%)", k_terrain_name[idx], elev_val,
                      static_cast<int>(elev_val * 100));
        dl->AddText({hx, hy - 16.f}, IM_COL32(255, 255, 255, 255), tooltip);
      }
    }
  }

} // namespace tools::worldedit
