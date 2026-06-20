#include "azgaar_reader.hpp"
#include <cctype>
#include <format>
#include <fstream>
#include <nlohmann/json.hpp>
#include <sstream>

using json = nlohmann::json;

namespace worldgen {

  namespace {

    // Some Azgaar exports embed lone Unicode surrogates (\uD800–\uDFFF) in note
    // text (ancient script inscriptions). These are invalid JSON per RFC 8259.
    // Replace any \uDxxx escape where the 4th hex digit >= '8' with the Unicode
    // replacement character � so nlohmann::json can parse the document.
    std::string sanitize_surrogates(const std::string &raw) {
      std::string out;
      out.reserve(raw.size());
      for (std::size_t i = 0; i < raw.size(); ++i) {
        if (i + 5 < raw.size() && raw[i] == '\\' && raw[i + 1] == 'u') {
          const char c2 = static_cast<char>(std::tolower(static_cast<unsigned char>(raw[i + 2])));
          const char c3 = static_cast<char>(std::tolower(static_cast<unsigned char>(raw[i + 3])));
          if (c2 == 'd' && c3 >= '8') {
            // Surrogate range U+D800–U+DFFF → replace with U+FFFD.
            out += "\\ufffd";
            i += 5;
            continue;
          }
        }
        out += raw[i];
      }
      return out;
    }

    // Azgaar exports occasionally store numeric fields as JSON strings.
    // These helpers never throw: they return the default when the type mismatches.
    float jfloat(const json &j, const char *key, float def = 0.f) noexcept {
      if (!j.contains(key))
        return def;
      const auto &v = j[key];
      if (v.is_number())
        return v.get<float>();
      if (v.is_string()) {
        try {
          return std::stof(v.get<std::string>());
        } catch (...) {
        }
      }
      return def;
    }

    int jint(const json &j, const char *key, int def = 0) noexcept {
      if (!j.contains(key))
        return def;
      const auto &v = j[key];
      if (v.is_number())
        return v.get<int>();
      if (v.is_boolean())
        return v.get<bool>() ? 1 : 0;
      if (v.is_string()) {
        try {
          return std::stoi(v.get<std::string>());
        } catch (...) {
        }
      }
      return def;
    }

    std::string jstr(const json &j, const char *key) noexcept {
      if (!j.contains(key))
        return {};
      const auto &v = j[key];
      if (v.is_string())
        return v.get<std::string>();
      return {};
    }

    // Safe array element access: returns def if out-of-bounds or wrong type.
    float jelem_float(const json &arr, std::size_t idx, float def = 0.f) noexcept {
      if (idx >= arr.size())
        return def;
      const auto &v = arr[idx];
      if (v.is_number())
        return v.get<float>();
      if (v.is_string()) {
        try {
          return std::stof(v.get<std::string>());
        } catch (...) {
        }
      }
      return def;
    }

    AzgaarBurg parse_burg(const json &j) {
      AzgaarBurg b;
      b.cell = jint(j, "cell");
      b.x = jfloat(j, "x");
      b.y = jfloat(j, "y");
      b.population = jfloat(j, "population");
      b.name = jstr(j, "name");
      b.type = jstr(j, "type");
      b.group = jstr(j, "group");
      b.capital = jint(j, "capital") != 0;
      b.port = jint(j, "port") != 0;
      return b;
    }

    AzgaarRiver parse_river(const json &j) {
      AzgaarRiver r;
      r.i = jint(j, "i");
      r.discharge = jfloat(j, "discharge");
      r.width = jfloat(j, "width");
      if (j.contains("cells") && j["cells"].is_array()) {
        r.cells.reserve(j["cells"].size());
        for (const auto &c : j["cells"])
          if (c.is_number())
            r.cells.push_back(c.get<int>());
      }
      return r;
    }

    AzgaarRoute parse_route(const json &j) {
      AzgaarRoute r;
      r.group = jstr(j, "group");
      if (j.contains("points") && j["points"].is_array()) {
        r.points.reserve(j["points"].size());
        for (const auto &pt : j["points"]) {
          if (pt.is_array() && pt.size() >= 3)
            r.points.push_back({jelem_float(pt, 0), jelem_float(pt, 1), jelem_float(pt, 2)});
        }
      }
      return r;
    }

    AzgaarMarker parse_marker(const json &j) {
      AzgaarMarker m;
      m.x = jfloat(j, "x");
      m.y = jfloat(j, "y");
      m.cell = jint(j, "cell");
      m.type = jstr(j, "type");
      return m;
    }

    AzgaarZone parse_zone(const json &j) {
      AzgaarZone z;
      z.name = jstr(j, "name");
      z.type = jstr(j, "type");
      if (j.contains("cells") && j["cells"].is_array()) {
        z.cells.reserve(j["cells"].size());
        for (const auto &c : j["cells"])
          if (c.is_number())
            z.cells.push_back(c.get<int>());
      }
      return z;
    }

    template <typename T> std::vector<T> parse_float_array(const json &j) {
      std::vector<T> out;
      out.reserve(j.size());
      for (const auto &v : j)
        out.push_back(v.get<T>());
      return out;
    }

  } // namespace

  std::expected<AzgaarWorld, std::string> load_azgaar(const std::string &path) {
    std::ifstream f(path);
    if (!f)
      return std::unexpected(std::format("Cannot open: {}", path));

    std::ostringstream oss;
    oss << f.rdbuf();
    const std::string sanitized = sanitize_surrogates(oss.str());

    json j;
    try {
      j = json::parse(sanitized);
    } catch (const json::exception &e) {
      return std::unexpected(std::format("JSON parse error: {}", e.what()));
    }

    AzgaarWorld world;

    try {

      // info
      if (j.contains("info")) {
        const auto &info = j["info"];
        world.info.width = jint(info, "width");
        world.info.height = jint(info, "height");
        world.info.seed = static_cast<uint32_t>(jint(info, "seed"));
      }

      // settings
      if (j.contains("settings")) {
        const auto &s = j["settings"];
        world.settings.distance_scale = jfloat(s, "distanceScale", 1.f);
        world.settings.distance_unit = jstr(s, "distanceUnit");
        if (world.settings.distance_unit.empty())
          world.settings.distance_unit = "km";
      }

      if (!j.contains("pack"))
        return std::unexpected("Missing 'pack' object");

      const auto &pack = j["pack"];

      // burgs — index 0 is a null placeholder in Azgaar's format
      if (pack.contains("burgs") && pack["burgs"].is_array()) {
        for (const auto &b : pack["burgs"]) {
          if (b.is_null() || !b.contains("cell"))
            continue;
          world.burgs.push_back(parse_burg(b));
        }
      }

      // rivers
      if (pack.contains("rivers") && pack["rivers"].is_array()) {
        for (const auto &r : pack["rivers"]) {
          if (r.is_null())
            continue;
          world.rivers.push_back(parse_river(r));
        }
      }

      // routes
      if (pack.contains("routes") && pack["routes"].is_array()) {
        for (const auto &r : pack["routes"]) {
          if (r.is_null())
            continue;
          world.routes.push_back(parse_route(r));
        }
      }

      // markers
      if (pack.contains("markers") && pack["markers"].is_array()) {
        for (const auto &m : pack["markers"]) {
          if (m.is_null())
            continue;
          world.markers.push_back(parse_marker(m));
        }
      }

      // zones
      if (pack.contains("zones") && pack["zones"].is_array()) {
        for (const auto &z : pack["zones"]) {
          if (z.is_null())
            continue;
          world.zones.push_back(parse_zone(z));
        }
      }

      // per-cell arrays — present only in full JSON export.
      // Azgaar stores cells as an array of per-cell objects, each with p:[x,y], h, biome.
      if (pack.contains("cells") && pack["cells"].is_array()) {
        const auto &arr = pack["cells"];
        AzgaarCells cells;
        const std::size_t n = arr.size();
        cells.x.reserve(n);
        cells.y.reserve(n);
        cells.h.reserve(n);
        cells.biome.reserve(n);
        cells.state.reserve(n);
        for (const auto &c : arr) {
          if (!c.is_object())
            continue;
          float cx = 0.f, cy = 0.f;
          if (c.contains("p") && c["p"].is_array() && c["p"].size() >= 2) {
            cx = jelem_float(c["p"], 0);
            cy = jelem_float(c["p"], 1);
          }
          cells.x.push_back(cx);
          cells.y.push_back(cy);
          cells.h.push_back(jfloat(c, "h"));
          cells.biome.push_back(static_cast<float>(jint(c, "biome")));
          cells.state.push_back(jint(c, "state", -1));
        }
        world.cells = std::move(cells);
      }

      // states
      if (pack.contains("states") && pack["states"].is_array()) {
        for (const auto &s : pack["states"]) {
          if (!s.is_object())
            continue;
          AzgaarState st;
          st.id = jint(s, "i");
          st.name = jstr(s, "name");
          std::string col = jstr(s, "color");
          if (col.size() == 7 && col[0] == '#') {
            st.color = (static_cast<uint32_t>(std::stoul(col.substr(1), nullptr, 16)) << 8) | 0xFFu;
          }
          world.states.push_back(std::move(st));
        }
      }

    } catch (const json::exception &e) {
      return std::unexpected(std::format("JSON extraction error: {}", e.what()));
    } catch (const std::exception &e) {
      return std::unexpected(std::format("Error reading world data: {}", e.what()));
    }

    return world;
  }

} // namespace worldgen
