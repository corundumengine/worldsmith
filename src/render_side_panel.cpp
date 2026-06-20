#include "render_side_panel.hpp"
#include "layout.hpp"
#include <algorithm>
#include <array>
#include <format>
#include <imgui.h>
#include <string>

namespace tools::worldedit {

  namespace {

    void input_text(const char *label, std::string &value, float width = 0.f) {
      std::array<char, 512> buf{};
      std::copy_n(value.c_str(), std::min(value.size(), buf.size() - 1), buf.data());
      if (width > 0.f)
        ImGui::SetNextItemWidth(width);
      if (ImGui::InputText(label, buf.data(), buf.size()))
        value = buf.data();
    }

    void section_header(const char *label) {
      ImGui::Spacing();
      ImGui::Separator();
      ImGui::TextDisabled("%s", label);
      ImGui::Spacing();
    }

    /// Center the viewport camera on a world tile coordinate.
    static void focus_on(EditorState &state, float tile_x, float tile_y) noexcept {
      const float px_x = tile_x * static_cast<float>(state.cell_px);
      const float px_y = tile_y * static_cast<float>(state.cell_px);
      state.camera_x = px_x - static_cast<float>(CANVAS_W) / 2.f;
      state.camera_y = px_y - static_cast<float>(CANVAS_H) / 2.f;
      if (state.world_loaded) {
        const float max_x = std::max(0.f, static_cast<float>(state.grid.width * state.cell_px - CANVAS_W));
        const float max_y = std::max(0.f, static_cast<float>(state.grid.height * state.cell_px - CANVAS_H));
        state.camera_x = std::clamp(state.camera_x, 0.f, max_x);
        state.camera_y = std::clamp(state.camera_y, 0.f, max_y);
      }
    }

  } // namespace

  void render_side_panel(EditorState &state, const FontHandles &, const tools::theme::ThemeColors &) {
    constexpr float path_w = static_cast<float>(PANEL_W) - 24.f;

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {8.f, 8.f});
    ImGui::BeginChild("##panel_inner", {static_cast<float>(PANEL_W), static_cast<float>(CANVAS_H)},
                      ImGuiChildFlags_None, ImGuiWindowFlags_None);

    // ── Terrain Palette ──────────────────────────────────────────
    ImGui::TextDisabled("TERRAIN PALETTE");
    ImGui::Spacing();

    ImDrawList *dl = ImGui::GetWindowDrawList();
    for (int i = 0; i < 10; ++i) {
      const auto terrain = static_cast<worldgen::TerrainType>(i);
      const bool selected = (state.selected_terrain == terrain);

      const ImVec2 cursor = ImGui::GetCursorScreenPos();
      // Colored swatch
      dl->AddRectFilled(cursor, {cursor.x + 20.f, cursor.y + 20.f}, k_terrain_color[i], 2.f);
      // ASCII char overlay
      dl->AddText({cursor.x + 6.f, cursor.y + 3.f}, IM_COL32_WHITE, k_terrain_char.data() + i,
                  k_terrain_char.data() + i + 1);

      ImGui::Dummy({20.f, 20.f});
      ImGui::SameLine(0.f, 8.f);

      const std::string btn_label = std::format("{}##t{}", k_terrain_name[i], i);
      if (selected)
        ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(80, 120, 80, 255));
      if (ImGui::Button(btn_label.c_str(), {static_cast<float>(PANEL_W) - 50.f, 20.f}))
        state.selected_terrain = terrain;
      if (selected)
        ImGui::PopStyleColor();
    }

    // ── Brush ─────────────────────────────────────────────────
    section_header("BRUSH");
    ImGui::Text("Radius: %d", state.brush_radius);
    ImGui::SetNextItemWidth(static_cast<float>(PANEL_W) - 20.f);
    ImGui::SliderInt("##brush", &state.brush_radius, 0, 8);

    // Elevation for painting
    ImGui::Text("Elevation: %d%%", static_cast<int>(state.selected_elevation * 100));
    ImGui::SetNextItemWidth(static_cast<float>(PANEL_W) - 20.f);
    if (ImGui::SliderFloat("##paint", &state.selected_elevation, 0.f, 1.f, "%.2f")) {
      state.selected_elevation = std::clamp(state.selected_elevation, 0.f, 1.f);
    }

    // ── Burgs ─────────────────────────────────────────────────
    ImGui::Spacing();
    ImGui::Separator();
    if (ImGui::CollapsingHeader("Burgs", ImGuiTreeNodeFlags_DefaultOpen)) {
      if (state.placing && state.edit_mode == EditMode::PlaceBurg) {
        if (ImGui::Button("Cancel Place##burg")) {
          state.placing = false;
          state.edit_mode = EditMode::Terrain;
        }
        ImGui::SameLine();
        ImGui::TextDisabled("Click the map to place");
      } else {
        if (ImGui::Button("Add Burg", {80.f, 0.f})) {
          state.edit_mode = EditMode::PlaceBurg;
          state.placing = true;
          state.selected_burg_idx = -1;
        }
      }
      if (state.selected_burg_idx >= 0 && state.selected_burg_idx < static_cast<int>(state.burgs.size())) {
        ImGui::SameLine();
        if (ImGui::Button("Focus##burg")) {
          const auto &b = state.burgs[state.selected_burg_idx];
          focus_on(state, b.x, b.y);
        }
        ImGui::SameLine();
        if (ImGui::Button("Delete##burg")) {
          state.burgs.erase(state.burgs.begin() + state.selected_burg_idx);
          state.selected_burg_idx = -1;
          state.dirty = true;
        }
      }

      if (state.burgs.empty()) {
        ImGui::TextDisabled("No burgs loaded");
      } else {
        ImGui::BeginChild("##burg_list", {0.f, 120.f}, ImGuiChildFlags_Borders);
        for (int i = 0; i < static_cast<int>(state.burgs.size()); ++i) {
          const auto &b = state.burgs[i];
          const bool sel = (i == state.selected_burg_idx);
          const std::string label =
              b.name.empty() ? std::format("({:.0f}, {:.0f})##b{}", b.x, b.y, i) : std::format("{}##b{}", b.name, i);
          if (ImGui::Selectable(label.c_str(), sel)) {
            state.selected_burg_idx = i;
            focus_on(state, b.x, b.y);
          }
        }
        ImGui::EndChild();
      }

      // Selected burg editing.
      if (state.selected_burg_idx >= 0 && state.selected_burg_idx < static_cast<int>(state.burgs.size())) {
        auto &b = state.burgs[state.selected_burg_idx];
        input_text("Name##burg_name", b.name, path_w - 20.f);
        input_text("Type##burg_type", b.type, path_w - 20.f);
        input_text("Group##burg_grp", b.group, path_w - 20.f);
        ImGui::SetNextItemWidth(80.f);
        if (ImGui::InputFloat("Pop##burg_pop", &b.population, 0.1f, 1.f, "%.1f")) {
          b.population = std::max(0.f, b.population);
          state.dirty = true;
        }
        ImGui::Checkbox("Capital##burg_cap", &b.capital);
        ImGui::SameLine();
        ImGui::Checkbox("Port##burg_port", &b.port);
        if (ImGui::IsItemDeactivatedAfterEdit())
          state.dirty = true;
      }
    }

    // ── Markers ───────────────────────────────────────────────
    ImGui::Spacing();
    ImGui::Separator();
    if (ImGui::CollapsingHeader("Markers", ImGuiTreeNodeFlags_DefaultOpen)) {
      if (state.placing && state.edit_mode == EditMode::PlaceMarker) {
        if (ImGui::Button("Cancel Place##marker")) {
          state.placing = false;
          state.edit_mode = EditMode::Terrain;
        }
        ImGui::SameLine();
        ImGui::TextDisabled("Click the map to place");
      } else {
        if (ImGui::Button("Add Marker", {80.f, 0.f})) {
          state.edit_mode = EditMode::PlaceMarker;
          state.placing = true;
          state.selected_marker_idx = -1;
        }
      }
      if (state.selected_marker_idx >= 0 && state.selected_marker_idx < static_cast<int>(state.markers.size())) {
        ImGui::SameLine();
        if (ImGui::Button("Focus##marker")) {
          const auto &m = state.markers[state.selected_marker_idx];
          focus_on(state, m.x, m.y);
        }
        ImGui::SameLine();
        if (ImGui::Button("Delete##marker")) {
          state.markers.erase(state.markers.begin() + state.selected_marker_idx);
          state.selected_marker_idx = -1;
          state.dirty = true;
        }
      }

      if (state.markers.empty()) {
        ImGui::TextDisabled("No markers loaded");
      } else {
        ImGui::BeginChild("##marker_list", {0.f, 100.f}, ImGuiChildFlags_Borders);
        for (int i = 0; i < static_cast<int>(state.markers.size()); ++i) {
          const auto &m = state.markers[i];
          const bool sel = (i == state.selected_marker_idx);
          const std::string label = std::format("{} ({:.0f},{:.0f})##m{}", m.type, m.x, m.y, i);
          if (ImGui::Selectable(label.c_str(), sel)) {
            state.selected_marker_idx = i;
            focus_on(state, m.x, m.y);
          }
        }
        ImGui::EndChild();
      }

      // Selected marker editing.
      if (state.selected_marker_idx >= 0 && state.selected_marker_idx < static_cast<int>(state.markers.size())) {
        auto &m = state.markers[state.selected_marker_idx];
        input_text("Type##marker_type", m.type, path_w - 20.f);
        if (ImGui::IsItemDeactivatedAfterEdit())
          state.dirty = true;
      }
    }

    // ── States ───────────────────────────────────────────────
    ImGui::Spacing();
    ImGui::Separator();
    if (ImGui::CollapsingHeader("States", ImGuiTreeNodeFlags_DefaultOpen)) {
      if (state.states.empty()) {
        ImGui::TextDisabled("No state data (import Azgaar full JSON)");
      } else {
        ImGui::BeginChild("##state_list", {0.f, 140.f}, ImGuiChildFlags_Borders);
        for (const auto &s : state.states) {
          const bool sel = (s.id == state.selected_state_idx);
          ImU32 col = s.color ? (s.color | 0xFF000000u) : IM_COL32(180, 180, 180, 255);
          const ImVec2 cursor = ImGui::GetCursorScreenPos();
          dl->AddRectFilled(cursor, {cursor.x + 14.f, cursor.y + 14.f}, col, 2.f);
          ImGui::Dummy({14.f, 14.f});
          ImGui::SameLine(0.f, 6.f);
          const std::string label = std::format("{}##s{}", s.name, s.id);
          if (ImGui::Selectable(label.c_str(), sel)) {
            if (sel) {
              state.selected_state_idx = -1;
            } else {
              state.selected_state_idx = s.id;
              state.crop_w = 0;
              state.crop_h = 0;
            }
            recompute_state_bbox(state);
            state.overview_dirty = true;
          }
        }
        ImGui::EndChild();
        if (state.selected_state_idx >= 0) {
          ImGui::TextDisabled("Region: (%d, %d) %d x %d", state.state_bbox_x, state.state_bbox_y, state.state_bbox_w,
                              state.state_bbox_h);
        }
      }
    }

    // ── Zoom info ─────────────────────────────────────────────
    section_header("VIEW");
    ImGui::Text("Zoom: %dpx/cell", state.cell_px);
    if (state.world_loaded) {
      ImGui::Text("Grid: %d x %d", state.grid.width, state.grid.height);

      // Show hover tile info
      if (state.hover_col >= 0 && state.hover_row >= 0 && state.grid.in_bounds(state.hover_col, state.hover_row)) {
        const auto t = state.grid.at(state.hover_col, state.hover_row);
        const int idx = static_cast<int>(t);
        ImGui::Separator();
        ImGui::Text("Hover: (%d, %d)", state.hover_col, state.hover_row);
        ImGui::Text("Terrain: %s", k_terrain_name[idx]);
        if (state.elevation_grid.in_bounds(state.hover_col, state.hover_row)) {
          const float elev = state.elevation_grid.at(state.hover_col, state.hover_row);
          ImGui::Text("Elevation: %.2f (%d%%)", elev, static_cast<int>(elev * 100));
        }
      }
    }
    if (!state.session_path.empty()) {
      ImGui::Separator();
      const std::string sp = state.session_path.filename().string();
      ImGui::Text("Session: %s", sp.c_str());
    }

    ImGui::EndChild();
    ImGui::PopStyleVar();
  }

} // namespace tools::worldedit
