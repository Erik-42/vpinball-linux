// license:GPLv3+
// IA Assistant — turn a table file into an analysis for the AI prompts.
//
// Sources handled:
//   .vpx / .vpt        OLE container (via table_reader)
//   .vpz archive       zip pack (table.json + parts/ + script.vbs)
//   .vpz directory     unpacked pack (same layout as a zip pack)

#include "common.h"
#include "table_reader.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <functional>
#include <sstream>

namespace iaassistant {
namespace {

constexpr size_t kMaxScriptLines = 400;
constexpr size_t kMaxScriptChars = 16000;

// Reads a file of the pack (relative path), whatever the underlying container.
using PackRead = std::function<bool(const std::string&, std::string&)>;

TableElement::Type type_from_string(const std::string& t)
{
   return part_type_category(t);
}

void append_part_from_json(TableAnalysis& analysis, const std::string& name, const nlohmann::json& j)
{
   TableElement el;
   el.name = name;
   if (j.contains("$type") && j["$type"].is_string()) {
      const std::string type = j["$type"].get<std::string>();
      el.type = type_from_string(type);
      el.type_name = part_type_name(type);
   }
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

// Keeps the real line count, stores an excerpt that fits the prompt budget.
void set_script(TableAnalysis& analysis, const std::string& script)
{
   analysis.scripts.clear();
   analysis.script_line_count = 0;
   std::istringstream in(script);
   std::string line;
   size_t chars = 0;
   while (std::getline(in, line)) {
      if (line.empty())
         continue;
      ++analysis.script_line_count;
      if (analysis.scripts.size() >= kMaxScriptLines || chars > kMaxScriptChars)
         continue;
      chars += line.size() + 1;
      analysis.scripts.push_back(line);
   }
}

bool analyze_pack(const PackRead& read, TableAnalysis& analysis)
{
   std::string tableJson;
   if (!read("table.json", tableJson))
      return false;

   analysis.format = "VPZ (pack)";
   try {
      nlohmann::json table = nlohmann::json::parse(tableJson);
      if (table.contains("name") && table["name"].is_string())
         analysis.name = table.value("name", "");
      if (analysis.name.empty() && table.contains("tableName") && table["tableName"].is_string())
         analysis.name = table.value("tableName", "");
      if (table.contains("version") && table["version"].is_string())
         analysis.version = table.value("version", "");
      if (analysis.version.empty() && table.contains("tableVersion") && table["tableVersion"].is_string())
         analysis.version = table.value("tableVersion", "");
      if (table.contains("author") && table["author"].is_string())
         analysis.author = table.value("author", "");
      if (table.contains("description") && table["description"].is_string())
         analysis.description = table.value("description", "");
      if (table.contains("parts") && table["parts"].is_array()) {
         for (const auto& partName : table["parts"]) {
            if (!partName.is_string())
               continue;
            const std::string name = partName.get<std::string>();
            std::string partJson;
            if (!read("parts/" + name + ".json", partJson)) {
               TableElement el;
               el.name = name;
               analysis.elements.push_back(std::move(el));
               continue;
            }
            append_part_from_json(analysis, name, nlohmann::json::parse(partJson));
         }
      }
   } catch (const std::exception&) {
      return false;
   }

   std::string script;
   if (read("script.vbs", script))
      set_script(analysis, script);
   return true;
}

void fill_from_raw(TableAnalysis& analysis, const RawTable& raw)
{
   analysis.format = raw.format;
   analysis.load_version = raw.load_version;
   analysis.name = raw.name;
   analysis.version = raw.version;
   analysis.author = raw.author;
   analysis.description = raw.description;
   analysis.script_protected = raw.script_protected;
   analysis.image_count = raw.image_count;
   analysis.sound_count = raw.sound_count;
   analysis.collection_count = raw.collection_count;
   analysis.elements = raw.elements;
   if (!raw.script.empty())
      set_script(analysis, raw.script);
}

} // namespace

TableAnalysis analyze_table_path(const std::string& table_path)
{
   namespace fs = std::filesystem;
   TableAnalysis analysis;
   analysis.filename = table_path;

   if (table_path.empty())
      return analysis;

   const fs::path path(table_path);

   if (fs::is_directory(path)) {
      const PackRead read = [&path](const std::string& entry, std::string& out) {
         std::ifstream in(path / entry, std::ios::binary);
         if (!in)
            return false;
         out.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
         return true;
      };
      analyze_pack(read, analysis);
      return analysis;
   }

   if (is_ole_container(table_path)) {
      fill_from_raw(analysis, read_ole_table(table_path));
      return analysis;
   }

   if (is_zip_archive(table_path)) {
      PackArchive archive(table_path);
      if (archive.ok()) {
         const PackRead read = [&archive](const std::string& entry, std::string& out) {
            return archive.read(entry, out);
         };
         if (analyze_pack(read, analysis))
            return analysis;
      }
      // Pack zip without table.json: try the folder the file lives in.
   }

   // Loose table.json next to the file, or pack folder addressed by its script/table.json.
   if (path.filename() == "table.json") {
      const fs::path dir = path.parent_path();
      const PackRead read = [&dir](const std::string& entry, std::string& out) {
         std::ifstream in(dir / entry, std::ios::binary);
         if (!in)
            return false;
         out.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
         return true;
      };
      analyze_pack(read, analysis);
      return analysis;
   }

   // Play path of a pack is often …/exampleTable.vpz/ExampleTable-v1.vpz (inner zip).
   const fs::path parent = path.parent_path();
   if (!parent.empty() && fs::exists(parent / "table.json")) {
      const PackRead read = [&parent](const std::string& entry, std::string& out) {
         std::ifstream in(parent / entry, std::ios::binary);
         if (!in)
            return false;
         out.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
         return true;
      };
      if (analyze_pack(read, analysis))
         return analysis;
   }

   // Unknown/unsupported container: keep a stub so callers still get the path.
   TableElement stub;
   stub.name = path.stem().string();
   stub.type_name = "Unknown";
   analysis.elements.push_back(stub);
   analysis.scripts.push_back("' Unsupported table container — no script extracted");
   return analysis;
}

} // namespace iaassistant
