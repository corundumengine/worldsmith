#pragma once
#include "common_imgui_fonts.hpp"
#include <imgui.h>

namespace tools::worldedit {

  struct FontHandles {
    ImFont *ui{};   ///< Proportional UI font (labels, panels).
    ImFont *mono{}; ///< Monospace font for the ASCII viewport.
  };

} // namespace tools::worldedit
