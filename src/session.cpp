#include "session.hpp"
#include "world_grid.hpp"
#include <fstream>
#include <nlohmann/json.hpp>

using json = nlohmann::json;

namespace tools::worldedit {

  std::expected<void, std::string> save_session(EditorState &state) {
    if (state.session_path.empty())
      return std::unexpected("No session path set");
    worldgen::WorldGridWithElevation grid;
    grid.terrain = state.grid;
    grid.elevation = state.elevation_grid;
    grid.state = state.state_grid;
    auto result = worldgen::save_worldgrid(state.session_path, grid);
    if (result) {
      // Also save companion POI JSON.
      if (auto poi_r = save_poi_json(state); !poi_r)
        return std::unexpected(poi_r.error());
      state.dirty = false;
    }
    return result;
  }

  std::expected<void, std::string> load_session(EditorState &state, const std::filesystem::path &path) {
    auto result = worldgen::load_worldgrid_with_elevation(path);
    if (!result)
      return std::unexpected(result.error());
    state.grid = std::move(result->terrain);
    state.elevation_grid = std::move(result->elevation);
    state.state_grid = std::move(result->state);
    state.session_path = path;
    state.world_loaded = true;
    state.dirty = false;
    state.camera_x = 0.f;
    state.camera_y = 0.f;

    // Load companion POI JSON (non-fatal if missing).
    if (auto poi_r = load_poi_json(state, path); !poi_r)
      state.status_msg = std::format("POI load: {}", poi_r.error());

    return {};
  }

  // -----------------------------------------------------------------------
  // POI companion JSON — one .wgrid.poi file alongside the .wgrid.
  // -----------------------------------------------------------------------

  std::filesystem::path poi_path(const std::filesystem::path &wgrid_path) {
    return std::filesystem::path(wgrid_path.string() + ".poi");
  }

  std::expected<void, std::string> save_poi_json(const EditorState &state) {
    const auto path = poi_path(state.session_path);
    json j;

    // Burgs
    json burgs_json = json::array();
    for (const auto &b : state.burgs) {
      burgs_json.push_back({
          {"cell", b.cell},
          {"x", b.x},
          {"y", b.y},
          {"population", b.population},
          {"name", b.name},
          {"type", b.type},
          {"group", b.group},
          {"capital", b.capital},
          {"port", b.port},
      });
    }
    j["burgs"] = std::move(burgs_json);

    // Markers
    json markers_json = json::array();
    for (const auto &m : state.markers) {
      markers_json.push_back({
          {"x", m.x},
          {"y", m.y},
          {"cell", m.cell},
          {"type", m.type},
      });
    }
    j["markers"] = std::move(markers_json);

    // States metadata
    json states_json = json::array();
    for (const auto &s : state.states) {
      states_json.push_back({
          {"id", s.id},
          {"name", s.name},
          {"color", s.color},
      });
    }
    j["states"] = std::move(states_json);
    j["selected_state_idx"] = state.selected_state_idx;

    try {
      std::ofstream f(path);
      if (!f)
        return std::unexpected(std::format("Cannot open POI file: {}", path.string()));
      f << j.dump(2);
      return {};
    } catch (const std::exception &e) {
      return std::unexpected(std::format("POI write error: {}", e.what()));
    }
  }

  std::expected<void, std::string> load_poi_json(EditorState &state, const std::filesystem::path &wgrid_path) {
    const auto path = poi_path(wgrid_path);
    std::ifstream f(path);
    if (!f) {
      // Missing file is not an error — just means no POI data yet.
      state.burgs.clear();
      state.markers.clear();
      return {};
    }

    json j;
    try {
      j = json::parse(f);
    } catch (const json::exception &e) {
      return std::unexpected(std::format("POI JSON parse error: {}", e.what()));
    }

    // Burgs
    state.burgs.clear();
    if (j.contains("burgs") && j["burgs"].is_array()) {
      for (const auto &b : j["burgs"]) {
        worldgen::AzgaarBurg burg;
        burg.cell = b.value("cell", 0);
        burg.x = b.value("x", 0.f);
        burg.y = b.value("y", 0.f);
        burg.population = b.value("population", 0.f);
        burg.name = b.value("name", "");
        burg.type = b.value("type", "");
        burg.group = b.value("group", "");
        burg.capital = b.value("capital", false);
        burg.port = b.value("port", false);
        state.burgs.push_back(std::move(burg));
      }
    }

    // States
    state.states.clear();
    if (j.contains("states") && j["states"].is_array()) {
      for (const auto &s : j["states"]) {
        worldgen::AzgaarState st;
        st.id = s.value("id", 0);
        st.name = s.value("name", "");
        st.color = s.value("color", 0u);
        state.states.push_back(std::move(st));
      }
    }
    state.selected_state_idx = j.value("selected_state_idx", -1);
    recompute_state_bbox(state);

    // Markers
    state.markers.clear();
    if (j.contains("markers") && j["markers"].is_array()) {
      for (const auto &m : j["markers"]) {
        worldgen::AzgaarMarker marker;
        marker.x = m.value("x", 0.f);
        marker.y = m.value("y", 0.f);
        marker.cell = m.value("cell", 0);
        marker.type = m.value("type", "");
        state.markers.push_back(std::move(marker));
      }
    }

    return {};
  }

} // namespace tools::worldedit
