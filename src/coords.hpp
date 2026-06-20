#pragma once
#include <optional>

namespace tools::worldedit {

  struct CellCoord {
    int col;
    int row;
  };

  /// Convert screen pixel position to grid cell coordinates.
  /// Returns nullopt if the position is outside the canvas or the grid.
  [[nodiscard]] inline std::optional<CellCoord> screen_to_cell(int px, int py, int canvas_x, int canvas_y, int canvas_w,
                                                               int canvas_h, float camera_x, float camera_y,
                                                               int cell_px, int grid_w, int grid_h) noexcept {
    if (cell_px <= 0)
      return std::nullopt;
    if (px < canvas_x || px >= canvas_x + canvas_w)
      return std::nullopt;
    if (py < canvas_y || py >= canvas_y + canvas_h)
      return std::nullopt;
    const int col = static_cast<int>(static_cast<float>(px - canvas_x) + camera_x) / cell_px;
    const int row = static_cast<int>(static_cast<float>(py - canvas_y) + camera_y) / cell_px;
    if (col < 0 || col >= grid_w || row < 0 || row >= grid_h)
      return std::nullopt;
    return CellCoord{col, row};
  }

} // namespace tools::worldedit
