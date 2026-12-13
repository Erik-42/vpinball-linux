// license:GPLv3+
// IA Assistant — Linux MsgPlugin entry point

#include "ia_assistant.h"

#include "plugins/MsgPlugin.h"
#include "plugins/VPXPlugin.h"
#include "plugins/LoggingPlugin.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <memory>
#include <string>
#include <thread>
#include <vector>

namespace {

const MsgPluginAPI* msgApi = nullptr;
VPXPluginAPI* vpxApi = nullptr;
uint32_t endpointId = 0;
unsigned int getVpxApiId = 0;
unsigned int onGameStartId = 0;
unsigned int onGameEndId = 0;

std::unique_ptr<iaassistant::Config> g_config;
std::unique_ptr<iaassistant::IClientAI> g_client;
std::atomic<bool> g_alive { false };
std::atomic<bool> g_analyze_running { false };

LPI_IMPLEMENT_CPP

void reload_client_from_settings();
void load_profiles_for_settings(const iaassistant::Config& cfg);
void notify(const std::string& msg, int ms);

// Active configuration preset (local Ollama, free-claude-code, freellmapi,
// openai…). Switching it copies that preset's values into the four fields
// below, so each provider keeps its own endpoint, key and model.
static std::vector<std::string> g_profileNames;
static std::vector<const char*> g_profileValues;
static std::string g_activeProfileName = "local";

MSGPI_STRING_VAL_SETTING(providerProp, "Provider", "AI Provider",
   "local | freellmapi | fcc (free-claude-code) | openai", true, "local", 64);
MSGPI_STRING_VAL_SETTING(apiBaseProp, "ApiBaseUrl", "API Base URL",
   "Empty = provider default (Ollama http://127.0.0.1:11434)", true, "", 512);
MSGPI_STRING_VAL_SETTING(apiKeyProp, "ApiKey", "API Key",
   "Optional for local Ollama", true, "", 512);
MSGPI_STRING_VAL_SETTING(modelProp, "Model", "Model name",
   "e.g. llama3.1:latest", true, "llama3.1:latest", 128);
MSGPI_BOOL_VAL_SETTING(autoAnalyzeProp, "AutoAnalyze", "Analyze table on game start",
   "Runs AI analysis in background when a table starts (does not block launch)", true, false);

static int profileChoice_Get()
{
   for (size_t i = 0; i < g_profileNames.size(); ++i)
      if (g_profileNames[i] == g_activeProfileName)
         return static_cast<int>(i);
   return 0;
}

static void profileChoice_Set(const int value)
{
   if (value < 0 || static_cast<size_t>(value) >= g_profileNames.size())
      return;
   const std::string name = g_profileNames[static_cast<size_t>(value)];
   // The conf file is authoritative: the value the host pushes while registering
   // already matches active_profile, so it is a no-op and real clicks do switch.
   iaassistant::Config cfg = iaassistant::Config::load(iaassistant::Config::default_config_path());
   if (name == cfg.active_profile)
      return;
   if (!cfg.use_profile(name)) {
      LPI_LOGI_CPP("IA Assistant: profil inconnu " + name);
      return;
   }
   providerProp_Set(cfg.api_provider.c_str());
   apiBaseProp_Set(cfg.api_base_url.c_str());
   apiKeyProp_Set(cfg.api_key.c_str());
   modelProp_Set(cfg.model.c_str());
   g_activeProfileName = name;
   cfg.save(iaassistant::Config::default_config_path());
   reload_client_from_settings();
   notify("IA Assistant: profil " + name + " (" + cfg.api_provider + ", " + cfg.model
         + ") — relancer VPX pour rafraîchir la liste des modèles",
      7000);
   LPI_LOGI_CPP("IA Assistant: profil actif " + name + " (" + cfg.api_provider + " "
      + (cfg.api_base_url.empty() ? "endpoint par defaut" : cfg.api_base_url) + ")");
}

static MsgSettingDef makeProfileChoiceSetting()
{
   g_profileValues.clear();
   for (const std::string& name : g_profileNames)
      g_profileValues.push_back(name.c_str());
   if (g_profileValues.empty())
      g_profileValues.push_back("local");
   MsgSettingDef def {
      .propId = "Profil",
      .name = "Profil",
      .description = "Configuration active : chaque profil garde son fournisseur, son URL, sa cle et son modele",
      .isUserEditable = 1,
      .type = MSGPI_SETTING_TYPE_INT,
      .intDef = { 0, static_cast<int>(g_profileValues.size()) - 1, profileChoice_Get(), g_profileValues.data(),
         &profileChoice_Get, &profileChoice_Set }
   };
   return def;
}

// Models found on this machine (Ollama) and on the configured remote provider.
// The enum below is read by the host as a dropdown; picking an entry fills the
// "Model" string, which stays the single source of truth (custom names allowed).
static std::vector<std::string> g_modelNames;
static std::vector<const char*> g_modelValues;
static int g_modelChoice = 0;
static bool g_modelChoiceLoaded = false;

static int modelChoice_Get()
{
   const char* current = modelProp_Get();
   if (current != nullptr)
      for (size_t i = 0; i < g_modelNames.size(); ++i)
         if (g_modelNames[i] == current)
            return static_cast<int>(i) + 1;
   return 0;
}

static void modelChoice_Set(const int value)
{
   if (!g_modelChoiceLoaded) {
      // Value pushed by the host while registering: "Model" is authoritative.
      g_modelChoiceLoaded = true;
      g_modelChoice = value;
      return;
   }
   if (value == g_modelChoice)
      return;
   g_modelChoice = value;
   if (value > 0 && static_cast<size_t>(value) <= g_modelNames.size())
      modelProp_Set(g_modelNames[static_cast<size_t>(value) - 1].c_str());
}

static MsgSettingDef makeModelChoiceSetting()
{
   g_modelValues.clear();
   g_modelValues.push_back("Custom (champ Model)");
   for (const std::string& name : g_modelNames)
      g_modelValues.push_back(name.c_str());
   MsgSettingDef def {
      .propId = "Models",
      .name = "Modèles détectés",
      .description = "Modèles disponibles sur cet ordinateur : choisir une entrée remplit le champ Model",
      .isUserEditable = 1,
      .type = MSGPI_SETTING_TYPE_INT,
      // Default = index of the model currently in use, so the dropdown shows it
      .intDef = { 0, static_cast<int>(g_modelValues.size()) - 1, modelChoice_Get(), g_modelValues.data(),
         &modelChoice_Get, &modelChoice_Set }
   };
   return def;
}

void load_profiles_for_settings(const iaassistant::Config& cfg)
{
   g_profileNames.clear();
   for (const auto& p : cfg.profiles)
      g_profileNames.push_back(p.name);
   if (g_profileNames.empty())
      for (const auto& p : iaassistant::Config::default_profiles())
         g_profileNames.push_back(p.name);
   g_activeProfileName = cfg.active_profile.empty() ? g_profileNames.front() : cfg.active_profile;
}

void reload_client_from_settings()
{
   const std::string config_path = iaassistant::Config::default_config_path();
   iaassistant::Config cfg = iaassistant::Config::load(config_path);

   // 1. Start from the active profile.
   if (!cfg.active_profile.empty())
      cfg.use_profile(cfg.active_profile);

   // A fresh host store hands us the compiled defaults, not the user's choice:
   // pushing them over a non-local profile would reset it silently.
   const std::string provider = providerProp_Get() ? providerProp_Get() : "";
   const std::string base = apiBaseProp_Get() ? apiBaseProp_Get() : "";
   const std::string key = apiKeyProp_Get() ? apiKeyProp_Get() : "";
   const std::string model = modelProp_Get() ? modelProp_Get() : "";
   const bool host_store_empty = provider == providerProp.stringDef.defVal && base.empty() && key.empty()
      && model == modelProp.stringDef.defVal;
   if (host_store_empty && cfg.api_provider != "local") {
      // Re-seed the settings from the profile so the UI shows the real values.
      providerProp_Set(cfg.api_provider.c_str());
      apiBaseProp_Set(cfg.api_base_url.c_str());
      apiKeyProp_Set(cfg.api_key.c_str());
      modelProp_Set(cfg.model.c_str());
   } else {
      // 2. Otherwise the edited fields win.
      if (!provider.empty())
         cfg.api_provider = iaassistant::normalize_provider(provider);
      cfg.api_base_url = base;
      cfg.api_key = key;
      if (!model.empty())
         cfg.model = model;
   }
   // Prefer snappy local defaults even if an old conf still has huge timeouts
   if (cfg.api_provider == "local" || cfg.api_provider.empty()) {
      if (cfg.timeout_seconds > 240)
         cfg.timeout_seconds = 240;
      if (cfg.max_tokens > 512)
         cfg.max_tokens = 512;
   }
   // 3. Store them back into that profile so each provider keeps its settings.
   cfg.sync_active_profile();
   g_activeProfileName = cfg.active_profile;
   g_config = std::make_unique<iaassistant::Config>(cfg);
   g_client = iaassistant::create_client(*g_config);
   cfg.save(config_path);
}

std::string current_table_path()
{
   if (!vpxApi)
      return {};
   VPXTableInfo info {};
   vpxApi->GetTableInfo(&info);
   return info.path ? std::string(info.path) : std::string();
}

void notify(const std::string& msg, int ms = 6000)
{
   if (vpxApi)
      vpxApi->PushNotification(msg.c_str(), ms);
   LPI_LOGI_CPP(msg);
}

void run_analyze_async()
{
   if (!g_client) {
      notify("IA Assistant: client not ready");
      return;
   }
   if (g_analyze_running.exchange(true)) {
      notify("IA Assistant: analysis already running…", 3000);
      return;
   }

   const std::string path = current_table_path();
   // Snapshot client config for the worker (settings reload stays on main thread)
   iaassistant::Config cfg = g_config ? *g_config : iaassistant::Config {};
   notify("IA Assistant: analyzing in background…", 4000);

   std::thread([path, cfg]() {
      struct Guard {
         ~Guard() { g_analyze_running = false; }
      } guard;

      if (!g_alive.load())
         return;

      auto client = iaassistant::create_client(cfg);
      iaassistant::TableAnalysis analysis = iaassistant::analyze_table_path(path);
      if (path.empty()) {
         if (g_alive.load())
            notify("IA Assistant: no table loaded");
         return;
      }

      {
         std::string progress = "IA Assistant: " + (analysis.name.empty() ? path : analysis.name);
         progress += " — " + std::to_string(analysis.elements.size()) + " éléments, "
            + std::to_string(analysis.script_line_count) + " lignes de script";
         if (!g_alive.load())
            return;
         notify(progress, 5000);
      }

      iaassistant::AIResult result = client->analyze_table(analysis);
      if (!g_alive.load())
         return;

      if (!result.success) {
         notify(std::string("IA Assistant error: ") + result.error_message, 10000);
         return;
      }
      // Long answers go to the plugin log; the notification keeps a short preview.
      LPI_LOGI_CPP(std::string("IA Assistant analysis:\n") + result.response);
      std::string preview = result.response;
      if (preview.size() > 280)
         preview = preview.substr(0, 277) + "...";
      notify(preview, 14000);
   }).detach();
}

void onGameStart(const unsigned int, void*, void*)
{
   reload_client_from_settings();
   notify(std::string("IA Assistant ready (") + (g_client ? g_client->provider_name() : "?") + ")");
   if (autoAnalyzeProp_Val)
      run_analyze_async();
}

void onGameEnd(const unsigned int, void*, void*)
{
}

} // namespace

MSGPI_EXPORT void MSGPIAPI IAAssistantPluginLoad(const uint32_t sessionId, const MsgPluginAPI* api)
{
   msgApi = api;
   endpointId = sessionId;
   LPISetup(endpointId, msgApi);
   g_alive = true;

   const iaassistant::Config boot = iaassistant::Config::load(iaassistant::Config::default_config_path());
   load_profiles_for_settings(boot);
   g_modelNames = iaassistant::list_models(boot);
   LPI_LOGI_CPP("IA Assistant: " + std::to_string(g_modelNames.size()) + " modèle(s) détecté(s), profil actif "
      + boot.active_profile + " (" + boot.api_provider + ")");

   static MsgSettingDef profileChoiceProp = makeProfileChoiceSetting();
   msgApi->RegisterSetting(endpointId, &profileChoiceProp);
   msgApi->RegisterSetting(endpointId, &providerProp);
   msgApi->RegisterSetting(endpointId, &apiBaseProp);
   msgApi->RegisterSetting(endpointId, &apiKeyProp);
   msgApi->RegisterSetting(endpointId, &modelProp);
   static MsgSettingDef modelChoiceProp = makeModelChoiceSetting();
   msgApi->RegisterSetting(endpointId, &modelChoiceProp);
   msgApi->RegisterSetting(endpointId, &autoAnalyzeProp);

   msgApi->BroadcastMsg(endpointId, getVpxApiId = msgApi->GetMsgID(VPXPI_NAMESPACE, VPXPI_MSG_GET_API), &vpxApi);
   msgApi->SubscribeMsg(endpointId, onGameStartId = msgApi->GetMsgID(VPXPI_NAMESPACE, VPXPI_EVT_ON_GAME_START), onGameStart, nullptr);
   msgApi->SubscribeMsg(endpointId, onGameEndId = msgApi->GetMsgID(VPXPI_NAMESPACE, VPXPI_EVT_ON_GAME_END), onGameEnd, nullptr);

   reload_client_from_settings();
   LPI_LOGI_CPP("IA Assistant plugin loaded (Linux MsgPlugin)");

   // Warm local Ollama in background so AutoAnalyze does not hit a cold runner.
   if (g_config && (g_config->api_provider == "local" || g_config->api_provider.empty())) {
      iaassistant::Config cfg = *g_config;
      std::thread([cfg]() {
         auto client = iaassistant::create_client(cfg);
         (void)client->call("ok");
      }).detach();
   }
}

MSGPI_EXPORT void MSGPIAPI IAAssistantPluginUnload()
{
   g_alive = false;
   // Give a detached worker a moment to notice unload before we drop APIs
   for (int i = 0; i < 50 && g_analyze_running.load(); ++i)
      std::this_thread::sleep_for(std::chrono::milliseconds(10));

   if (msgApi) {
      msgApi->UnsubscribeMsg(onGameStartId, onGameStart, nullptr);
      msgApi->UnsubscribeMsg(onGameEndId, onGameEnd, nullptr);
      msgApi->ReleaseMsgID(getVpxApiId);
      msgApi->ReleaseMsgID(onGameStartId);
      msgApi->ReleaseMsgID(onGameEndId);
   }
   g_client.reset();
   g_config.reset();
   vpxApi = nullptr;
   msgApi = nullptr;
}
