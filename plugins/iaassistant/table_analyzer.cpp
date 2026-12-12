// license:GPLv3+
// IA Assistant — table path analysis (Linux: VPZ folder / table.json)

#include "common.h"

#include <filesystem>
#include <fstream>
#include <sstream>

namespace iaassistant {
namespace {

TableElement::Type type_from_string(const std::string& t)
{
   if (t == "bumper") return TableElement::Type::BUMPER;
   if (t == "flipper") return TableElement::Type::FLIPPER;
   if (t == "target" || t == "hittarget" || t == "droptarget") return TableElement::Type::TARGET;
   if (t == "drain" || t == "kicker") return t == "drain" ? TableElement::Type::DRAIN : TableElement::Type::KICKER;
   if (t == "light") return TableElement::Type::LIGHT;
   if (t == "trigger") return TableElement::Type::TRIGGER;
   if (t == "wall" || t == "rubber") return TableElement::Type::WALL;
   if (t == "decal") return TableElement::Type::DECAL;
   if (t == "textbox") return TableElement::Type::TEXTBOX;
   return TableElement::Type::OTHER;
}

void append_part_from_json(TableAnalysis& analysis, const std::string& name, const nlohmann::json& j)
{
   TableElement el;
   el.name = name;
   if (j.contains("$type") && j["$type"].is_string())
      el.type = type_from_string(j["$type"].get<std::string>());
   if (j.contains("center") && j["center"].is_object()) {
      el.x = j["center"].value("x", 0.f);
      el.y = j["center"].value("y", 0.f);
   } else if (j.contains("x")) {
      el.x = j.value("x", 0.f);
      el.y = j.value("y", 0.f);
   }
   if (j.contains("rotation"))
      el.rotation = j.value("rotation", 0.f);
   analysis.elements.push_back(std::move(el));
}

bool analyze_vpz_dir(const std::filesystem::path& dir, TableAnalysis& analysis)
{
   namespace fs = std::filesystem;
   const fs::path table_json = dir / "table.json";
   if (!fs::exists(table_json))
      return false;

   analysis.filename = dir.string();
   try {
      std::ifstream in(table_json);
      nlohmann::json table;
      in >> table;
      if (table.contains("name"))
         analysis.version = table.value("name", "");
      if (table.contains("parts") && table["parts"].is_array()) {
         for (const auto& partName : table["parts"]) {
            if (!partName.is_string())
               continue;
            const std::string name = partName.get<std::string>();
            const fs::path partFile = dir / "parts" / (name + ".json");
            if (!fs::exists(partFile)) {
               TableElement el;
               el.name = name;
               analysis.elements.push_back(el);
               continue;
            }
            std::ifstream pin(partFile);
            nlohmann::json pj;
            pin >> pj;
            append_part_from_json(analysis, name, pj);
         }
      }
   } catch (...) {
      return false;
   }

   const fs::path script = dir / "script.vbs";
   if (fs::exists(script)) {
      std::ifstream sin(script);
      std::string line;
      int n = 0;
      while (std::getline(sin, line) && n < 40) {
         if (!line.empty()) {
            analysis.scripts.push_back(line);
            ++n;
         }
      }
   }
   return true;
}

} // namespace

TableAnalysis analyze_table_path(const std::string& table_path)
{
   namespace fs = std::filesystem;
   TableAnalysis analysis;
   analysis.filename = table_path;

   if (table_path.empty())
      return analysis;

   fs::path path(table_path);
   if (fs::is_directory(path)) {
      analyze_vpz_dir(path, analysis);
      return analysis;
   }

   // Loose table.json next to file, or .vpz directory naming
   if (path.extension() == ".json" && path.filename() == "table.json") {
      analyze_vpz_dir(path.parent_path(), analysis);
      return analysis;
   }

   // Folder pack: play path is often …/exampleTable.vpz/ExampleTable-v1.vpz (zip)
   // while table.json + parts/ live in the parent directory.
   if (path.extension() == ".vpz" || path.extension() == ".vpx") {
      const fs::path parent = path.parent_path();
      if (!parent.empty() && fs::exists(parent / "table.json") && analyze_vpz_dir(parent, analysis))
         return analysis;
      if (fs::exists(path) && fs::is_directory(path) && analyze_vpz_dir(path, analysis))
         return analysis;
   }

   // Binary .vpx/.vpz zip without adjacent table.json — stub only
   analysis.filename = path.string();
   TableElement stub;
   stub.name = path.stem().string();
   stub.type = TableElement::Type::OTHER;
   analysis.elements.push_back(stub);
   analysis.scripts.push_back("' Binary .vpx/.vpz file — deep parse not implemented yet");
   return analysis;
}

} // namespace iaassistant
