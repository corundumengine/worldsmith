#include "render_status_bar.hpp"
#include "layout.hpp"
#include <format>
#include <imgui.h>

namespace tools::worldedit {

  void render_status_bar(const EditorState &state) {
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {6.f, 4.f});
    ImGui::BeginChild("##status", {static_cast<float>(WINDOW_W), static_cast<float>(STATUS_H)}, ImGuiChildFlags_None,
                      ImGuiWindowFlags_NoScrollbar);
    ImGui::PopStyleVar();

    ImDrawList *dl = ImGui::GetWindowDrawList();
    const ImVec2 p0 = ImGui::GetWindowPos();
    dl->AddRectFilled(p0, {p0.x + WINDOW_W, p0.y + STATUS_H}, IM_COL32(30, 30, 40, 255));

    if (!state.status_msg.empty()) {
      ImGui::TextDisabled("%s", state.status_msg.c_str());
      ImGui::SameLine(0.f, 20.f);
    }

    if (state.world_loaded && state.hover_col >= 0) {
      const int idx = static_cast<int>(state.grid.at(state.hover_col, state.hover_row));
      ImGui::Text("(%d, %d)  %s", state.hover_col, state.hover_row, k_terrain_name[idx]);
    } else if (state.world_loaded) {
      ImGui::TextDisabled("Hover over world to inspect");
    } else {
      ImGui::TextDisabled("No world loaded");
    }

    if (state.dirty) {
      ImGui::SameLine(static_cast<float>(WINDOW_W) - 80.f);
      ImGui::TextColored({1.f, 0.8f, 0.2f, 1.f}, "UNSAVED");
    }

    if (state.world_loaded && state.cell_px < CELL_PX_OVERVIEW_THRESHOLD) {
      ImGui::SameLine(static_cast<float>(WINDOW_W) - 220.f);
      ImGui::TextColored({0.5f, 0.8f, 1.f, 1.f}, "OVERVIEW  |  read only");
    }

    ImGui::EndChild();
  }

} // namespace tools::worldedit
