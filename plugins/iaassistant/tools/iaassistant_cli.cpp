// license:GPLv3+
// Standalone CLI to test IA Assistant without launching VPX.
//
// Build:
//   ./plugins/iaassistant/tools/build-cli.sh
//
// Usage:
//   ./plugins/iaassistant/tools/iaassistant-cli analyze <path-to-table.vpz-dir>
//   ./plugins/iaassistant/tools/iaassistant-cli ask "prompt"
//   ./plugins/iaassistant/tools/iaassistant-cli suggest <path-to-table.vpz-dir>
//
// Env / config:
//   ~/.config/vpinball/iaassistant.conf
//   IA_PROVIDER, IA_MODEL, IA_BASE_URL, IA_API_KEY

#include "../common.h"

#include <cstdlib>
#include <iostream>
#include <string>

static void apply_env(iaassistant::Config& cfg)
{
   if (const char* v = std::getenv("IA_PROVIDER"); v && *v)
      cfg.api_provider = v;
   if (const char* v = std::getenv("IA_MODEL"); v && *v)
      cfg.model = v;
   if (const char* v = std::getenv("IA_BASE_URL"); v && *v)
      cfg.api_base_url = v;
   if (const char* v = std::getenv("IA_API_KEY"); v && *v)
      cfg.api_key = v;
}

static void print_analysis(const iaassistant::TableAnalysis& a)
{
   std::cout << "file: " << a.filename << "\n";
   std::cout << "parts: " << a.elements.size() << "\n";
   for (const auto& e : a.elements) {
      std::cout << "  - " << e.name
                << " type=" << static_cast<int>(e.type)
                << " @(" << e.x << "," << e.y << ")\n";
   }
   if (!a.scripts.empty()) {
      std::cout << "script lines (sample): " << a.scripts.size() << "\n";
      for (size_t i = 0; i < a.scripts.size() && i < 8; ++i)
         std::cout << "    " << a.scripts[i] << "\n";
   }
}

static void usage(const char* argv0)
{
   std::cerr
      << "Usage:\n"
      << "  " << argv0 << " analyze <table.vpz-dir|table.json>\n"
      << "  " << argv0 << " ask <prompt...>\n"
      << "  " << argv0 << " suggest <table.vpz-dir>\n"
      << "\nConfig: " << iaassistant::Config::default_config_path() << "\n"
      << "Env: IA_PROVIDER IA_MODEL IA_BASE_URL IA_API_KEY\n";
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

   if (cmd == "analyze") {
      if (argc < 3) {
         usage(argv[0]);
         return 2;
      }
      auto analysis = iaassistant::analyze_table_path(argv[2]);
      print_analysis(analysis);
      return analysis.elements.empty() ? 1 : 0;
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
                << "\nparts: " << analysis.elements.size()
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
      return 0;
   }

   usage(argv[0]);
   return 2;
}
