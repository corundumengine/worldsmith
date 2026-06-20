#pragma once
#include <array>
#include <expected>
#include <optional>
#include <string>
#include <vector>

namespace worldgen {

  struct AzgaarInfo {
    int width{};
    int height{};
    uint32_t seed{};
  };

  struct AzgaarSettings {
    float distance_scale{1.f};
    std::string distance_unit;
  };

  struct AzgaarBurg {
    int cell{};
    float x{};
    float y{};
    float population{};
    std::string name;
    std::string type;  ///< e.g. "River", "Naval", "Lake", "Hunting", "Highland", "Generic"
    std::string group; ///< e.g. "capital", "city", "town", "village", "fort"
    bool capital{};
    bool port{};
  };

  struct AzgaarRiver {
    int i{};
    std::vector<int> cells;
    float discharge{};
    float width{};
  };

  /// Each point is [x, y, elevation].
  struct AzgaarRoute {
    std::string group;
    std::vector<std::array<float, 3>> points;
  };

  struct AzgaarMarker {
    float x{};
    float y{};
    int cell{};
    std::string type;
  };

  struct AzgaarZone {
    std::vector<int> cells;
    std::string name;
    std::string type;
  };

  struct AzgaarState {
    int id{};
    std::string name;
    uint32_t color{}; ///< RGBA, 0 = unset.
  };

  /// Per-cell attribute arrays — present only in the full JSON export.
  struct AzgaarCells {
    std::vector<float> x;
    std::vector<float> y;
    std::vector<float> h; ///< elevation 0–100
    std::vector<float> biome;
    std::vector<float> temp;
    std::vector<float> prec;
    std::vector<int> state; ///< state index, -1 = unassigned.
  };

  struct AzgaarWorld {
    AzgaarInfo info;
    AzgaarSettings settings;
    std::vector<AzgaarBurg> burgs;
    std::vector<AzgaarRiver> rivers;
    std::vector<AzgaarRoute> routes;
    std::vector<AzgaarMarker> markers;
    std::vector<AzgaarZone> zones;
    std::vector<AzgaarState> states;
    std::optional<AzgaarCells> cells; ///< Absent when loaded from minimal export.
  };

  /// Load an Azgaar JSON file (minimal or full export).
  /// @return Parsed world, or an error message string.
  [[nodiscard]] std::expected<AzgaarWorld, std::string> load_azgaar(const std::string &path);

} // namespace worldgen
