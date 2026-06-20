#pragma once
#include "canvas_context.hpp"
#include "editor_state.hpp"
#include "imgui_fonts.hpp"

namespace tools {
  struct ToolApp;
}

namespace tools::worldedit {

  /// Render the ASCII terrain grid into the provided canvas context.
  /// The caller is responsible for creating and ending the child window.
  void render_viewport(ToolApp &app, tools::CanvasContext ctx, EditorState &state, const FontHandles &fonts);

} // namespace tools::worldedit
