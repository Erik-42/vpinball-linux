// license:GPLv3+
// IA Assistant — shared types (Linux / MsgPlugin)

#pragma once

#include <string>
#include <vector>
#include <map>
#include <memory>
#include <nlohmann/json.hpp>

namespace iaassistant {

struct Config {
   std::string api_provider = "local"; // local | freellmapi | fcc | openai
   std::string api_key;
   std::string api_base_url; // empty → provider default
   std::string model = "llama3.1:latest";
   int max_tokens = 80; // short local replies (Ollama only sends bytes when done)
   double temperature = 0.3;
   int timeout_seconds = 180; // llama3.1 on laptop often needs 1–3 min once warm

   static Config load(const std::string& config_path);
   bool save(const std::string& config_path) const;
   static std::string default_config_path();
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
   std::string name;
   float x = 0.f, y = 0.f, z = 0.f;
   float rotation = 0.f;
   std::map<std::string, std::string> properties;
};

struct TableAnalysis {
   std::string filename;
   std::string version;
   std::vector<TableElement> elements;
   std::string physics_config;
   std::vector<std::string> scripts;
};

struct AIResult {
   bool success = false;
   std::string response;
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

constexpr const char* ERR_NOT_CONFIGURED = "IA client not configured";
constexpr const char* ERR_CONNECTION_FAILED = "Failed to connect to AI service";
constexpr const char* ERR_TIMEOUT = "Request timeout";

} // namespace iaassistant
