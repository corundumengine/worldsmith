#include "azgaar_reader.hpp"
#include "editor_state.hpp"
#include "export.hpp"
#include "imgui_fonts.hpp"
#include "input.hpp"
#include "layout.hpp"
#include "render_side_panel.hpp"
#include "render_status_bar.hpp"
#include "render_viewport.hpp"
#include "session.hpp"
#include "tool_app.hpp"
#include "ui_theme.hpp"
#include "world_grid.hpp"
#include <algorithm>
#include <imgui.h>
#include <print>

using tools::CanvasContext;
using tools::theme::ApplyEditorThemeRefined;
using tools::theme::load_theme;
using tools::theme::ThemeColors;

namespace we = tools::worldedit;

// ---------------------------------------------------------------------------
// Font loading
// ---------------------------------------------------------------------------

[[nodiscard]] static we::FontHandles load_fonts() {
  ImGuiIO &io = ImGui::GetIO();
  io.Fonts->Clear();
  const std::string ui_path = "fonts/CrimsonText-Regular.ttf";
  we::FontHandles fonts;
  fonts.ui = io.Fonts->AddFontFromFileTTF(ui_path.c_str(), 18.f);
  fonts.mono = io.Fonts->AddFontFromFileTTF(ui_path.c_str(), 14.f);
  return fonts;
}

// ---------------------------------------------------------------------------
// Azgaar import helper
// ---------------------------------------------------------------------------

static void do_import_azgaar(we::EditorState &state) {
  if (state.azgaar_json_path.empty()) {
    state.status_msg = "Error: no Azgaar JSON path set";
    return;
  }
  std::println("[Worldsmith] Loading Azgaar JSON: {}", state.azgaar_json_path);
  auto world_result = worldgen::load_azgaar(state.azgaar_json_path);
  if (!world_result) {
    state.status_msg = std::format("Import failed: {}", world_result.error());
    std::println(stderr, "[Worldsmith] {}", state.status_msg);
    return;
  }
  std::println("[Worldsmith] Rasterizing world (scale={:.2f})…", state.import_scale);
  auto grid_result = worldgen::paint_terrain_grid(*world_result, state.import_scale);
  if (!grid_result) {
    state.status_msg = std::format("Rasterize failed: {}", grid_result.error());
    std::println(stderr, "[Worldsmith] {}", state.status_msg);
    return;
  }
  state.grid = std::move(grid_result->terrain);
  state.elevation_grid = std::move(grid_result->elevation);
  state.state_grid = std::move(grid_result->state);
  state.states = std::move(world_result->states);
  state.selected_state_idx = -1;
  recompute_state_bbox(state);

  // Convert burg/marker coordinates from Azgaar export space → grid tile space.
  state.burgs = std::move(world_result->burgs);
  for (auto &b : state.burgs) {
    b.x *= state.import_scale;
    b.y *= state.import_scale;
  }
  state.markers = std::move(world_result->markers);
  for (auto &m : state.markers) {
    m.x *= state.import_scale;
    m.y *= state.import_scale;
  }
  state.selected_burg_idx = -1;
  state.selected_marker_idx = -1;
  state.world_loaded = true;
  state.dirty = true;
  state.camera_x = 0.f;
  state.camera_y = 0.f;
  state.status_msg = std::format("Imported {}×{} world ({} burgs, {} markers) from Azgaar JSON", state.grid.width,
                                 state.grid.height, state.burgs.size(), state.markers.size());
  std::println("[Worldsmith] {}", state.status_msg);
}

// ---------------------------------------------------------------------------
// Entry point
// ---------------------------------------------------------------------------

int main(int argc, char *argv[]) {
  we::EditorState state;

  // Accept an optional argument: Azgaar JSON or .wgrid session.
  if (argc == 2) {
    const std::string arg = argv[1];
    if (arg.ends_with(".json")) {
      state.azgaar_json_path = arg;
      state.import_scale = 1.f;
      do_import_azgaar(state);
      if (!state.world_loaded)
        return 1;
    } else {
      if (auto r = load_session(state, arg); !r) {
        std::println(stderr, "[Worldsmith] Failed to load session: {}", r.error());
        return 1;
      }
    }
  }

  const std::string title =
      state.world_loaded ? "Worldsmith :: " + state.session_path.filename().string() : "Worldsmith";

  tools::ToolApp app{we::WINDOW_W, we::WINDOW_H, title};

  // Fonts must be loaded after ImGui context is created (inside ToolApp ctor).
  const we::FontHandles fonts = load_fonts();

  ThemeColors theme;
  if (auto t = load_theme("editor_dark.json"); t)
    theme = *t;
  else {
    std::println(stderr, "[Worldsmith] Theme load failed — using fallback");
    theme = ApplyEditorThemeRefined();
  }

  bool running = true;

  app.run([&]() {
    if (!running) {
      app.close();
      return;
    }

    we::handle_input(state, running);

    // Consume action flags.
    if (state.do_import_azgaar) {
      state.do_import_azgaar = false;
      do_import_azgaar(state);
      state.overview_dirty = true;
    }
    if (state.do_load_session) {
      state.do_load_session = false;
      if (!state.session_path.empty()) {
        if (auto r = load_session(state, state.session_path); !r)
          state.status_msg = std::format("Load failed: {}", r.error());
        else {
          state.status_msg = std::format("Loaded {}×{}", state.grid.width, state.grid.height);
          state.overview_dirty = true;
        }
      }
    }
    if (state.do_save_session) {
      state.do_save_session = false;
      if (state.session_path.empty())
        state.status_msg = "Save cancelled: no path set";
      else if (auto r = save_session(state); !r)
        state.status_msg = std::format("Save failed: {}", r.error());
      else
        state.status_msg = std::format("Saved to {}", state.session_path.string());
    }
    if (state.do_export) {
      state.do_export = false;
      if (auto r = export_world(state); !r)
        state.status_msg = std::format("Export failed: {}", r.error());
      else
        state.status_msg = std::format("Exported to '{}'", state.export_output_dir);
    }

    // Full-screen root window with menu bar.
    const ImGuiIO &io = ImGui::GetIO();
    ImGui::SetNextWindowPos({0.f, 0.f});
    ImGui::SetNextWindowSize(io.DisplaySize);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0.f, 0.f});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
    ImGui::Begin("##root", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar |
                     ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus |
                     ImGuiWindowFlags_MenuBar);
    ImGui::PopStyleVar(2);

    // ── Menu bar ──────────────────────────────────────────────────────────
    if (ImGui::BeginMenuBar()) {
      if (ImGui::BeginMenu("File")) {
        if (ImGui::MenuItem("Import Azgaar JSON...", "Ctrl+I"))
          state.show_import_dialog = true;
        ImGui::Separator();
        if (ImGui::MenuItem("Load Session...", "Ctrl+O"))
          state.show_load_dialog = true;
        if (ImGui::MenuItem("Save Session As...", "Ctrl+S", false, state.world_loaded))
          state.show_save_dialog = true;
        ImGui::Separator();
        if (ImGui::MenuItem("Export to Tilemaps...", "Ctrl+E", false, state.world_loaded))
          state.show_export_dialog = true;
        ImGui::Separator();
        if (ImGui::MenuItem("Quit", "Esc"))
          running = false;
        ImGui::EndMenu();
      }
      ImGui::EndMenuBar();
    }
    // ── End menu bar ──────────────────────────────────────────────────────

    // ── Import Azgaar dialog ──────────────────────────────────────────
    if (state.show_import_dialog) {
      ImGui::SetNextWindowSize({480.f, 0.f});
      ImGui::Begin("Import Azgaar JSON", &state.show_import_dialog, ImGuiWindowFlags_AlwaysAutoResize);

      ImGui::TextDisabled("Full JSON export path:");
      {
        std::array<char, 512> buf{};
        std::copy_n(state.azgaar_json_path.c_str(), std::min(state.azgaar_json_path.size(), buf.size() - 1),
                    buf.data());
        ImGui::SetNextItemWidth(440.f);
        if (ImGui::InputText("##azgaar_path", buf.data(), buf.size()))
          state.azgaar_json_path = buf.data();
      }
      ImGui::SetNextItemWidth(120.f);
      ImGui::InputFloat("Scale", &state.import_scale, 0.1f, 0.5f, "%.2f");
      state.import_scale = std::max(0.1f, state.import_scale);
      ImGui::Spacing();
      if (ImGui::Button("Import", {120.f, 0.f})) {
        state.show_import_dialog = false;
        state.do_import_azgaar = true;
      }
      ImGui::SameLine();
      if (ImGui::Button("Cancel", {120.f, 0.f})) {
        state.show_import_dialog = false;
      }
      ImGui::End();
    }

    // ── Load Session dialog ──────────────────────────────────────────
    if (state.show_load_dialog) {
      ImGui::SetNextWindowSize({480.f, 0.f});
      ImGui::Begin("Load Session", &state.show_load_dialog, ImGuiWindowFlags_AlwaysAutoResize);

      ImGui::TextDisabled(".wgrid file path:");
      {
        std::array<char, 512> buf{};
        const std::string cur = state.session_path.string();
        std::copy_n(cur.c_str(), std::min(cur.size(), buf.size() - 1), buf.data());
        ImGui::SetNextItemWidth(440.f);
        if (ImGui::InputText("##load_path", buf.data(), buf.size()))
          state.session_path = buf.data();
      }
      ImGui::Spacing();
      if (ImGui::Button("Load", {120.f, 0.f})) {
        state.show_load_dialog = false;
        state.do_load_session = true;
      }
      ImGui::SameLine();
      if (ImGui::Button("Cancel", {120.f, 0.f})) {
        state.show_load_dialog = false;
      }
      ImGui::End();
    }

    // ── Save Session dialog ──────────────────────────────────────────
    if (state.show_save_dialog) {
      ImGui::SetNextWindowSize({480.f, 0.f});
      ImGui::Begin("Save Session", &state.show_save_dialog, ImGuiWindowFlags_AlwaysAutoResize);

      ImGui::TextDisabled(".wgrid file path:");
      {
        std::array<char, 512> buf{};
        const std::string cur = state.session_path.string();
        std::copy_n(cur.c_str(), std::min(cur.size(), buf.size() - 1), buf.data());
        ImGui::SetNextItemWidth(440.f);
        if (ImGui::InputText("##save_path", buf.data(), buf.size()))
          state.session_path = buf.data();
      }
      ImGui::Spacing();
      const bool can_save = !state.session_path.empty();
      if (!can_save)
        ImGui::BeginDisabled();
      if (ImGui::Button("Save", {120.f, 0.f})) {
        state.show_save_dialog = false;
        state.do_save_session = true;
      }
      if (!can_save)
        ImGui::EndDisabled();
      ImGui::SameLine();
      if (ImGui::Button("Cancel", {120.f, 0.f})) {
        state.show_save_dialog = false;
      }
      ImGui::End();
    }

    // ── Export dialog ────────────────────────────────────────────────
    if (state.show_export_dialog) {
      ImGui::SetNextWindowSize({520.f, 0.f});
      ImGui::Begin("Export to Tilemaps", &state.show_export_dialog, ImGuiWindowFlags_AlwaysAutoResize);

      ImGui::TextDisabled("Output directory:");
      {
        std::array<char, 512> buf{};
        std::copy_n(state.export_output_dir.c_str(), std::min(state.export_output_dir.size(), buf.size() - 1),
                    buf.data());
        ImGui::SetNextItemWidth(480.f);
        if (ImGui::InputText("##export_out", buf.data(), buf.size()))
          state.export_output_dir = buf.data();
      }
      ImGui::TextDisabled("Terrain mapping:");
      {
        std::array<char, 512> buf{};
        std::copy_n(state.export_mapping_path.c_str(), std::min(state.export_mapping_path.size(), buf.size() - 1),
                    buf.data());
        ImGui::SetNextItemWidth(480.f);
        if (ImGui::InputText("##export_map", buf.data(), buf.size()))
          state.export_mapping_path = buf.data();
      }
      ImGui::SetNextItemWidth(120.f);
      ImGui::InputFloat("Scale", &state.export_scale, 0.1f, 0.5f, "%.2f");
      state.export_scale = std::max(0.1f, state.export_scale);
      ImGui::SameLine();
      ImGui::SetNextItemWidth(80.f);
      ImGui::InputInt("Chunk size", &state.export_chunk_size);
      state.export_chunk_size = std::max(16, state.export_chunk_size);

      ImGui::Spacing();
      ImGui::Separator();
      ImGui::TextDisabled("CROP REGION");
      if (state.selected_state_idx >= 0) {
        auto s = std::ranges::find_if(state.states, [&](const auto &st) { return st.id == state.selected_state_idx; });
        const char *name = s != state.states.end() ? s->name.c_str() : "?";
        ImGui::TextDisabled("State: %s", name);
      } else {
        ImGui::TextDisabled("State: none (full world)");
      }
      ImGui::SetNextItemWidth(80.f);
      ImGui::InputInt("X", &state.crop_x);
      ImGui::SameLine();
      ImGui::SetNextItemWidth(80.f);
      ImGui::InputInt("Y", &state.crop_y);
      ImGui::SameLine();
      ImGui::SetNextItemWidth(80.f);
      ImGui::InputInt("W", &state.crop_w);
      ImGui::SameLine();
      ImGui::SetNextItemWidth(80.f);
      ImGui::InputInt("H", &state.crop_h);
      if (state.world_loaded && (state.crop_w > 0 || state.crop_h > 0)) {
        const int ecw = state.crop_w > 0 ? std::min(state.crop_w, state.grid.width - state.crop_x) : state.grid.width;
        const int ech = state.crop_h > 0 ? std::min(state.crop_h, state.grid.height - state.crop_y) : state.grid.height;
        ImGui::TextDisabled("Effective: %d x %d tiles", ecw > 0 ? ecw : 0, ech > 0 ? ech : 0);
      }
      ImGui::SameLine();
      if (ImGui::SmallButton("Reset##crop")) {
        state.crop_x = 0;
        state.crop_y = 0;
        state.crop_w = 0;
        state.crop_h = 0;
        state.selected_state_idx = -1;
      }

      ImGui::Spacing();
      if (ImGui::Button("Export", {120.f, 0.f})) {
        state.show_export_dialog = false;
        state.do_export = true;
      }
      ImGui::SameLine();
      if (ImGui::Button("Cancel", {120.f, 0.f})) {
        state.show_export_dialog = false;
      }
      ImGui::End();
    }

    // Canvas viewport.
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0.f, 0.f});
    ImGui::BeginChild("##viewport", {static_cast<float>(we::CANVAS_W), static_cast<float>(we::CANVAS_H)},
                      ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    {
      ImDrawList *dl = ImGui::GetWindowDrawList();
      const ImVec2 origin = ImGui::GetWindowPos();
      dl->PushClipRect(origin, {origin.x + we::CANVAS_W, origin.y + we::CANVAS_H}, true);
      CanvasContext ctx{dl, origin};
      we::render_viewport(app, ctx, state, fonts);
      dl->PopClipRect();
    }
    ImGui::EndChild();
    ImGui::PopStyleVar();

    ImGui::SameLine(0.f, 0.f);

    // Side panel.
    ImGui::BeginChild("##side", {static_cast<float>(we::PANEL_W), static_cast<float>(we::CANVAS_H)},
                      ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar);
    {
      ImDrawList *dl = ImGui::GetWindowDrawList();
      const ImVec2 sep = ImGui::GetCursorScreenPos();
      dl->AddRectFilled(sep, {sep.x + 1.f, sep.y + static_cast<float>(we::CANVAS_H)}, IM_COL32(60, 60, 80, 255));
      we::render_side_panel(state, fonts, theme);
    }
    ImGui::EndChild();

    we::render_status_bar(state);

    ImGui::End();
  });

  tools::destroy_tool_texture(app, state.overview_tex);
  return 0;
}
