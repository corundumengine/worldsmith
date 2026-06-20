#pragma once
#include "editor_state.hpp"
#include <expected>
#include <string>

namespace tools::worldedit {

  /// Export the WorldGrid to chunk JSON files and a manifest.
  /// Derives the ground layer and features layer entirely from state.grid —
  /// Road/River cells go to the features layer, everything else to the ground layer.
  /// Also writes a "poi" layer from state.burgs and state.markers with POI sprites.
  [[nodiscard]] std::expected<void, std::string> export_world(const EditorState &state);

} // namespace tools::worldedit
