#pragma once
#include "editor_state.hpp"
#include "imgui_fonts.hpp"
#include "ui_theme.hpp"

namespace tools::worldedit {

  /// Render the right-side panel: terrain palette, brush controls, load/export/session.
  /// May set action flags on state (do_load_session, do_save_session, do_export).
  void render_side_panel(EditorState &state, const FontHandles &fonts, const tools::theme::ThemeColors &theme);

} // namespace tools::worldedit
