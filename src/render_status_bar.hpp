#pragma once
#include "editor_state.hpp"

namespace tools::worldedit {

  /// Render the bottom status bar (cursor position, terrain at cursor, dirty flag).
  void render_status_bar(const EditorState &state);

} // namespace tools::worldedit
