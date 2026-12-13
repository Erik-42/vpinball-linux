// license:GPLv3+
// Standalone CLI to test IA Assistant without launching VPX.
//
// Build:
//   ./plugins/iaassistant/tools/build-cli.sh
//
// Usage:
//   ./plugins/iaassistant/tools/iaassistant-cli analyze <table.vpx|table.vpz|pack-dir>
//   ./plugins/iaassistant/tools/iaassistant-cli dump    <table.vpx|table.vpz|pack-dir>
//   ./plugins/iaassistant/tools/iaassistant-cli ask "prompt"
//   ./plugins/iaassistant/tools/iaassistant-cli suggest <table.vpx|table.vpz|pack-dir>
//
// Env / config:
//   ~/.config/vpinball/iaassistant.conf (profils multiples)
//   IA_PROFILE, IA_PROVIDER, IA_MODEL, IA_BASE_URL, IA_API_KEY

#include "../common.h"
#include "../local_discovery.h"
#include "../report.h"

#include <cstdlib>
#include <iostream>
#include <map>
#include <string>

static void apply_env(iaassistant::Config& cfg)
{
   if (const char* v = std::getenv("IA_PROFILE"); v && *v) {
      if (!cfg.use_profile(v))
         std::cerr << "profil inconnu: " << v << "\n";
   }
   if (const char* v = std::getenv("IA_PROVIDER"); v && *v)
      cfg.api_provider = v;
   if (const char* v = std::getenv("IA_MODEL"); v && *v)
      cfg.model = v;
   if (const char* v = std::getenv("IA_BASE_URL"); v && *v)
      cfg.api_base_url = v;
   if (const char* v = std::getenv("IA_API_KEY"); v && *v)
      cfg.api_key = v;
   if (const char* v = std::getenv("IA_TIMEOUT"); v && *v)
      cfg.timeout_seconds = std::atoi(v);
   if (const char* v = std::getenv("IA_MAX_TOKENS"); v && *v)
      cfg.max_tokens = std::atoi(v);
}

static void print_analysis(const iaassistant::TableAnalysis& a, bool with_script)
{
   std::cout << "file: " << a.filename << "\n";
   if (!a.format.empty())
      std::cout << "format: " << a.format << "\n";
   if (!a.name.empty())
      std::cout << "name: " << a.name << "\n";
   if (!a.version.empty())
      std::cout << "version: " << a.version << "\n";
   if (!a.author.empty())
      std::cout << "author: " << a.author << "\n";
   if (!a.description.empty())
      std::cout << "description: " << a.description.substr(0, 160) << "\n";
   if (a.image_count || a.sound_count || a.collection_count)
      std::cout << "assets: " << a.image_count << " images, " << a.sound_count << " sounds, "
                << a.collection_count << " collections\n";
   std::cout << "script: ";
   if (a.script_protected) {
      std::cout << "protected (contenu indisponible)\n";
   } else {
      std::cout << a.script_line_count << " lignes";
      if (a.scripts.size() < a.script_line_count)
         std::cout << " (extrait conservé: " << a.scripts.size() << ")";
      std::cout << "\n";
   }

   std::map<std::string, int> counts;
   for (const auto& e : a.elements)
      ++counts[e.type_name.empty() ? std::string("Other") : e.type_name];
   std::cout << "parts: " << a.elements.size();
   if (!counts.empty()) {
      std::cout << " (";
      bool first = true;
      for (const auto& [type, count] : counts) {
         if (!first)
            std::cout << ", ";
         std::cout << type << " " << count;
         first = false;
      }
      std::cout << ")";
   }
   std::cout << "\n";

   size_t shown = 0;
   for (const auto& e : a.elements) {
      if (shown++ >= 20)
         break;
      std::cout << "  - " << e.name << " [" << (e.type_name.empty() ? "?" : e.type_name) << "]\n";
   }
   if (a.elements.size() > 20)
      std::cout << "  … " << (a.elements.size() - 20) << " autres\n";

   if (with_script && !a.scripts.empty()) {
      std::cout << "script (extrait):\n";
      for (size_t i = 0; i < a.scripts.size() && i < 20; ++i)
         std::cout << "    " << a.scripts[i] << "\n";
      if (a.scripts.size() > 20)
         std::cout << "    … " << (a.scripts.size() - 20) << " lignes\n";
   }
}

static void usage(const char* argv0)
{
   std::cerr
      << "Usage:\n"
      << "  " << argv0 << " analyze <table.vpx|table.vpz|pack-dir>\n"
      << "  " << argv0 << " dump    <table.vpx|table.vpz|pack-dir>\n"
      << "  " << argv0 << " prompt  <table.vpx|table.vpz|pack-dir>   (prompt sans appel modèle)\n"
      << "  " << argv0 << " models                                (modèles détectés + serveur d'origine)\n"
      << "  " << argv0 << " discover                              (serveurs IA locaux détectés)\n"
      << "  " << argv0 << " profiles                              (profils configurés)\n"
      << "  " << argv0 << " ask <prompt...>\n"
      << "  " << argv0 << " suggest <table.vpx|table.vpz|pack-dir>\n"
      << "\nConfig: " << iaassistant::Config::default_config_path() << "\n"
      << "Env: IA_PROFILE IA_PROVIDER IA_MODEL IA_BASE_URL IA_API_KEY IA_TIMEOUT IA_MAX_TOKENS\n";
}

int main(int argc, char** argv)
{
   if (argc < 2) {
      usage(argv[0]);
      return 2;
   }

   const std::string cmd = argv[1];
   iaassistant::Config cfg = iaassistant::Config::load(iaassistant::Config::default_config_path());
   apply_env(cfg);
   auto client = iaassistant::create_client(cfg);

   if (cmd == "analyze" || cmd == "dump") {
      if (argc < 3) {
         usage(argv[0]);
         return 2;
      }
      auto analysis = iaassistant::analyze_table_path(argv[2]);
      print_analysis(analysis, cmd == "dump");
      return analysis.elements.empty() ? 1 : 0;
   }

   if (cmd == "profiles") {
      iaassistant::Config conf = iaassistant::Config::load(iaassistant::Config::default_config_path());
      std::cout << "fichier: " << iaassistant::Config::default_config_path() << "\n";
      std::cout << "profil actif: " << conf.active_profile << "\n";
      for (const auto& p : conf.profiles) {
         std::cout << (p.name == conf.active_profile ? " * " : "   ") << p.name << " [" << p.provider << "]"
                   << " base=" << (p.api_base_url.empty() ? iaassistant::provider_default_base(p.provider) : p.api_base_url)
                   << " model=" << (p.model.empty() ? "(non défini)" : p.model)
                   << " cle=" << (p.api_key.empty() ? "(aucune)" : "********") << "\n";
      }
      return 0;
   }

   if (cmd == "models" || cmd == "discover") {
      const auto sources = iaassistant::discover_models(cfg);
      std::map<std::string, int> per_endpoint;
      for (const auto& src : sources)
         ++per_endpoint[src.endpoint];
      std::cout << "profil=" << cfg.active_profile << " provider=" << cfg.api_provider << " base="
                << (cfg.api_base_url.empty() ? iaassistant::provider_default_base(cfg.api_provider) : cfg.api_base_url)
                << "\n";
      for (const auto& [endpoint, count] : per_endpoint)
         std::cout << "  serveur " << endpoint << " -> " << count << " modèle(s)\n";
      if (sources.empty()) {
         std::cout << "aucun modèle détecté (Ollama/server OpenAI-compatible démarré ?)\n";
         return 1;
      }
      std::cout << sources.size() << " modèle(s):\n";
      for (const auto& src : sources) {
         std::cout << "  - " << src.model;
         if (src.model == cfg.model)
            std::cout << "  (actuel)";
         std::cout << "  [" << src.provider << " " << src.base_url << "]\n";
      }
      return 0;
   }

   if (cmd == "prompt") {
      if (argc < 3) {
         usage(argv[0]);
         return 2;
      }
      auto analysis = iaassistant::analyze_table_path(argv[2]);
      std::cout << iaassistant::table_prompt_preview(analysis) << "\n";
      return 0;
   }

   if (cmd == "ask") {
      if (argc < 3) {
         usage(argv[0]);
         return 2;
      }
      std::string prompt;
      for (int i = 2; i < argc; ++i) {
         if (i > 2)
            prompt += ' ';
         prompt += argv[i];
      }
      std::cout << "provider=" << client->provider_name()
                << " model=" << cfg.model << "\n";
      auto result = client->call(prompt);
      if (!result.success) {
         std::cerr << "error: " << result.error_message << "\n";
         return 1;
      }
      if (!result.model.empty() && result.model != cfg.model)
         std::cout << "modele résolu: " << result.model << "\n";
      std::cout << result.response << "\n";
      return 0;
   }

   if (cmd == "suggest") {
      if (argc < 3) {
         usage(argv[0]);
         return 2;
      }
      auto analysis = iaassistant::analyze_table_path(argv[2]);
      std::cout << "file: " << analysis.filename
                << "\nname: " << analysis.name
                << "\nparts: " << analysis.elements.size()
                << "\nscript: " << (analysis.script_protected ? "protected"
                                                             : std::to_string(analysis.script_line_count) + " lignes")
                << "\nprovider=" << client->provider_name()
                << " model=" << cfg.model
                << "\n--- AI (peut prendre 30-90s si le modele est froid) ---\n";
      std::cout.flush();
      auto result = client->suggest_improvements(analysis);
      if (!result.success) {
         std::cerr << "error: " << result.error_message << "\n"
                   << "Astuce: chauffer Ollama avec: ollama run " << cfg.model << " \"hi\"\n";
         return 1;
      }
      std::cout << result.response << "\n";
      const std::string report
         = iaassistant::write_table_report(argv[2], analysis, client->provider_name(), result);
      if (!report.empty())
         std::cout << "\nrapport: " << report << "\n";
      return 0;
   }

   usage(argv[0]);
   return 2;
}
