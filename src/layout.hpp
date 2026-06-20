#pragma once
#include <array>
#include <imgui.h>

namespace tools::worldedit {

  constexpr int WINDOW_W = 1770;
  constexpr int WINDOW_H = 1000;
  constexpr int PANEL_W = 360;
  constexpr int MENUBAR_H = 22;
  constexpr int STATUS_H = 26;
  constexpr int CANVAS_W = WINDOW_W - PANEL_W;              ///< 1410
  constexpr int CANVAS_H = WINDOW_H - STATUS_H - MENUBAR_H; ///< 952

  constexpr int CELL_PX_MIN = 1;
  constexpr int CELL_PX_OVERVIEW_THRESHOLD = 14;
  constexpr int CELL_PX_MAX = 24;
  constexpr int CELL_PX_DEFAULT = 14;

  // ASCII character and color for each TerrainType (indexed by enum value).
  // Order matches TerrainType: Ocean Beach Plains Hills Mountains Forest Desert Tundra River Road
  constexpr std::array<char, 10> k_terrain_char = {'~', '.', ',', 'n', '^', 'T', ':', '*', '=', '+'};

  constexpr std::array<ImU32, 10> k_terrain_color = {
      IM_COL32(30, 80, 160, 255),   // Ocean
      IM_COL32(220, 200, 120, 255), // Beach
      IM_COL32(80, 160, 60, 255),   // Plains
      IM_COL32(110, 150, 60, 255),  // Hills
      IM_COL32(160, 140, 120, 255), // Mountains
      IM_COL32(30, 100, 40, 255),   // Forest
      IM_COL32(220, 180, 60, 255),  // Desert
      IM_COL32(200, 220, 240, 255), // Tundra
      IM_COL32(60, 160, 210, 255),  // River
      IM_COL32(160, 140, 100, 255), // Road
  };

  constexpr std::array<const char *, 10> k_terrain_name = {"Ocean",  "Beach",  "Plains", "Hills", "Mountains",
                                                           "Forest", "Desert", "Tundra", "River", "Road"};

} // namespace tools::worldedit
