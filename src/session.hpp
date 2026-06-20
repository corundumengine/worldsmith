#pragma once
#include "editor_state.hpp"
#include <expected>
#include <filesystem>
#include <string>

namespace tools::worldedit {

  /// Save the WorldGrid to state.session_path (.wgrid binary format).
  [[nodiscard]] std::expected<void, std::string> save_session(EditorState &state);

  /// Load a WorldGrid from the given path into state.
  [[nodiscard]] std::expected<void, std::string> load_session(EditorState &state, const std::filesystem::path &path);

  /// Derive the POI companion path from a .wgrid path (e.g. "foo.wgrid" → "foo.wgrid.poi").
  [[nodiscard]] std::filesystem::path poi_path(const std::filesystem::path &wgrid_path);

  /// Save burg + marker list to a companion JSON file next to the .wgrid.
  [[nodiscard]] std::expected<void, std::string> save_poi_json(const EditorState &state);

  /// Load burg + marker list from a companion JSON file. Missing file = empty lists (not an error).
  [[nodiscard]] std::expected<void, std::string> load_poi_json(EditorState &state,
                                                               const std::filesystem::path &wgrid_path);

} // namespace tools::worldedit
