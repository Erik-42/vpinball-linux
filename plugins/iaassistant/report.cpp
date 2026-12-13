// license:GPLv3+
// Markdown report written next to the analysed table.

#include "report.h"

#include <algorithm>
#include <chrono>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>

namespace iaassistant {

// Writes "<table name>.md" next to the table: readable report of the analysis,
// including which provider/model answered.
std::string write_table_report(const std::string& table_path, const TableAnalysis& analysis,
   const std::string& provider_name, const AIResult& result)
{
   namespace fs = std::filesystem;
   if (table_path.empty())
      return {};

   const fs::path table(table_path);
   const std::string stem = table.stem().string();
   if (stem.empty())
      return {};
   fs::path dir = table.parent_path();
   if (dir.empty())
      dir = ".";

   const fs::path report = dir / (stem + ".md");
   std::ofstream out(report, std::ios::binary | std::ios::trunc);
   if (!out)
      return {};

   const auto now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
   std::tm tm {};
   localtime_r(&now, &tm);

   std::ostringstream md;
   md << "# " << (analysis.name.empty() ? stem : analysis.name) << "\n\n";
   md << "| | |\n|---|---|\n";
   md << "| Fichier | `" << table.filename().string() << "` |\n";
   if (!analysis.version.empty())
      md << "| Version | " << analysis.version << " |\n";
   if (!analysis.author.empty())
      md << "| Auteur | " << analysis.author << " |\n";
   if (!analysis.format.empty())
      md << "| Format | " << analysis.format << " |\n";
   md << "| Elements | " << analysis.elements.size() << " |\n";
   md << "| Script | "
      << (analysis.script_protected ? std::string("protege") : std::to_string(analysis.script_line_count) + " lignes")
      << " |\n";
   if (analysis.image_count || analysis.sound_count)
      md << "| Assets | " << analysis.image_count << " images, " << analysis.sound_count << " sons |\n";
   md << "| Provider | " << provider_name << " |\n";
   md << "| Modele | " << (result.model.empty() ? std::string("(non precise)") : result.model) << " |\n";
   md << "| Genere le | " << std::put_time(&tm, "%Y-%m-%d %H:%M") << " |\n\n";
   if (!analysis.description.empty()) {
      // VPX stores CRLF and runs of spaces: flatten for a clean blockquote.
      std::string description = analysis.description;
      std::replace(description.begin(), description.end(), '\r', ' ');
      std::string flat;
      bool pending_space = false;
      for (const char c : description) {
         if (c == ' ' || c == '\t' || c == '\n') {
            pending_space = !flat.empty();
            continue;
         }
         if (pending_space)
            flat += ' ';
         pending_space = false;
         flat += c;
      }
      if (flat.size() > 400)
         flat = flat.substr(0, 397) + "...";
      md << "> " << flat << "\n\n";
   }
   md << "## Analyse\n\n" << result.response << "\n\n";
   md << "---\nRapport genere par IA Assistant (VPinball Linux) — Erik-42 / Basille_Corp "
         "(https://basillecorp.dev/)\n";

   out << md.str();
   out.close();
   if (!out)
      return {};
   return report.string();
}

} // namespace iaassistant
