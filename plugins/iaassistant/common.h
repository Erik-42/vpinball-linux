// license:GPLv3+
// IA Assistant — shared types (Linux / MsgPlugin)

#pragma once

#include <string>
#include <vector>
#include <map>
#include <memory>
#include <nlohmann/json.hpp>

namespace iaassistant {

// One connection preset: a provider with its endpoint, key and model.
// Several can be stored side by side; only the active one is used.
struct ProviderProfile {
   std::string name = "local";     // display name / id in the settings dropdown
   std::string provider = "local"; // local | freellmapi | fcc | openai
   std::string api_base_url;       // empty → provider default
   std::string api_key;
   std::string model = "llama3.1:latest";
};

// "free-claude-code" → "fcc", "ollama" → "local", "" → "local"…
std::string normalize_provider(const std::string& provider);

// Default endpoint of a provider (used when api_base_url is empty).
std::string provider_default_base(const std::string& provider);

// Providers offered in the settings dropdown, in display order.
std::vector<std::string> known_providers();

struct Config {
   // Active profile, flattened so the HTTP client keeps a single source of truth.
   std::string api_provider = "local"; // local | freellmapi | fcc | openai
   std::string api_key;
   std::string api_base_url; // empty → provider default
   std::string model = "llama3.1:latest";
   int max_tokens = 320; // enough for a few complete bullets, still fast on CPU
   double temperature = 0.3;
   int timeout_seconds = 180; // llama3.1 on laptop often needs 1–3 min once warm

   std::string active_profile = "local";
   std::vector<ProviderProfile> profiles; // includes the active one
   bool discover_local = true;            // scan local AI servers for models

   static Config load(const std::string& config_path);
   bool save(const std::string& config_path) const;
   static std::string default_config_path();
   static std::vector<ProviderProfile> default_profiles();

   const ProviderProfile* profile(const std::string& name) const;
   // Copy that profile into the flat fields (keeps the others untouched).
   bool use_profile(const std::string& name);
   // Write the flat fields back into the active profile (create it if needed).
   void sync_active_profile();
};

struct TableElement {
   enum class Type {
      BUMPER,
      FLIPPER,
      TARGET,
      DRAIN,
      LIGHT,
      TRIGGER,
      WALL,
      KICKER,
      DECAL,
      TEXTBOX,
      OTHER
   };

   Type type = Type::OTHER;
   std::string type_name; // engine item type ("Bumper", "Ramp", …)
   std::string name;
   float x = 0.f, y = 0.f, z = 0.f;
   float rotation = 0.f;
   std::map<std::string, std::string> properties;
};

struct TableAnalysis {
   std::string filename;
   std::string name;
   std::string version;
   std::string author;
   std::string description;
   std::string format;      // "VPX (OLE)", "VPZ (pack)"…
   std::string physics_config;
   int load_version = 0;
   bool script_protected = false;
   int script_line_count = 0;
   int image_count = 0;
   int sound_count = 0;
   int collection_count = 0;
   std::vector<TableElement> elements;
   std::vector<std::string> scripts; // script excerpt, one entry per line
};

struct AIResult {
   bool success = false;
   std::string response;
   std::string model; // model actually used (resolved when "auto" is requested)
   std::string error_message;
   nlohmann::json metadata = nlohmann::json::object();
};

struct GenerationOptions {
   enum class Difficulty { BEGINNER, INTERMEDIATE, EXPERT };

   std::string manufacturer = "Custom";
   std::string theme = "Generic";
   Difficulty difficulty = Difficulty::INTERMEDIATE;
   bool include_scripts = true;
};

class IClientAI {
public:
   virtual ~IClientAI() = default;
   virtual AIResult call(const std::string& prompt) = 0;
   virtual AIResult analyze_table(const TableAnalysis& analysis) = 0;
   virtual AIResult generate_elements(const GenerationOptions& options) = 0;
   virtual AIResult suggest_improvements(const TableAnalysis& analysis) = 0;
   virtual bool is_configured() const = 0;
   virtual std::string provider_name() const = 0;
};

std::unique_ptr<IClientAI> create_client(const Config& config);

TableAnalysis analyze_table_path(const std::string& table_path);

// Every model reachable from this machine (local servers + configured
// providers), deduplicated. See local_discovery.h for the endpoint details.
std::vector<std::string> list_models(const Config& config);

// Prompt that would be sent for an analysis, without calling any model.
// local=true mirrors the short local wording (3 bullets, small script budget).
std::string table_prompt_preview(const TableAnalysis& analysis, bool local = true);

constexpr const char* ERR_NOT_CONFIGURED = "IA client not configured";
constexpr const char* ERR_CONNECTION_FAILED = "Failed to connect to AI service";
constexpr const char* ERR_TIMEOUT = "Request timeout";

} // namespace iaassistant
