// license:GPLv3+
// IA Assistant — Linux MsgPlugin entry point

#include "ia_assistant.h"

#include "http_util.h"
#include "local_discovery.h"
#include "report.h"

#include "plugins/MsgPlugin.h"
#include "plugins/VPXPlugin.h"
#include "plugins/LoggingPlugin.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <memory>
#include <algorithm>
#include <set>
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

// Filled at plugin load from local_discovery: every model reachable on this
// machine, aligned with the "Modèles détectés" dropdown.
static std::vector<std::string> g_modelNames;
static std::vector<iaassistant::ModelSource> g_modelSources;

MSGPI_STRING_VAL_SETTING(providerProp, "Provider", "AI Provider",
   "local | freellmapi | fcc (free-claude-code) | openai", true, "local", 64);
MSGPI_STRING_VAL_SETTING(apiBaseProp, "ApiBaseUrl", "API Base URL",
   "Empty = provider default (Ollama http://127.0.0.1:11434)", true, "", 512);
// API key with a connection check: setting a key tests the endpoint in the
// background and refreshes the model list when the provider answers.
static char g_apiKeyValue[512] = "";
static std::atomic<bool> g_keyTestRunning { false };
static void test_connection_async();

static const char* apiKey_Get()
{
   return g_apiKeyValue;
}

static void apiKey_Set(const char* value)
{
   const std::string next = value ? value : "";
   if (next == g_apiKeyValue)
      return;
   snprintf(g_apiKeyValue, sizeof(g_apiKeyValue), "%s", next.c_str());
   if (next.empty())
      return;
   test_connection_async();
}

static MsgSettingDef apiKeyProp { .propId = "ApiKey",
   .name = "API Key",
   .description = "Cle du fournisseur, testee automatiquement des la saisie (puis modèles rafraichis)",
   .isUserEditable = 1,
   .type = MSGPI_SETTING_TYPE_STRING,
   .stringDef = { "", &apiKey_Get, &apiKey_Set } };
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

// Push the edited fields into the active profile before switching away, so a
// value typed just before the change is not lost.
static void store_fields_into(iaassistant::Config& cfg)
{
   if (providerProp_Get() && *providerProp_Get())
      cfg.api_provider = iaassistant::normalize_provider(providerProp_Get());
   if (apiBaseProp_Get())
      cfg.api_base_url = apiBaseProp_Get();
   if (apiKey_Get())
      cfg.api_key = apiKey_Get();
   if (modelProp_Get() && *modelProp_Get())
      cfg.model = modelProp_Get();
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
   store_fields_into(cfg);
   cfg.sync_active_profile();
   if (!cfg.use_profile(name)) {
      LPI_LOGI_CPP("IA Assistant: profil inconnu " + name);
      return;
   }
   providerProp_Set(cfg.api_provider.c_str());
   apiBaseProp_Set(cfg.api_base_url.c_str());
   apiKey_Set(cfg.api_key.c_str());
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

struct ChoiceData {
   std::vector<std::string> labels;
   std::vector<const char*> values;
};

static std::vector<std::unique_ptr<ChoiceData>> g_choiceData;
static std::vector<std::unique_ptr<MsgSettingDef>> g_choiceDefs;
static bool g_profileChoiceSuppress = false;
static bool g_modelChoiceSuppress = false;

static ChoiceData* newChoiceData()
{
   g_choiceData.push_back(std::make_unique<ChoiceData>());
   return g_choiceData.back().get();
}

static MsgSettingDef* retainDef(MsgSettingDef def)
{
   g_choiceDefs.push_back(std::make_unique<MsgSettingDef>(def));
   return g_choiceDefs.back().get();
}

static MsgSettingDef* buildProfileChoiceSetting()
{
   ChoiceData* data = newChoiceData();
   data->labels = g_profileNames;
   if (data->labels.empty())
      data->labels.push_back("local");
   for (const std::string& label : data->labels)
      data->values.push_back(label.c_str());
   return retainDef(MsgSettingDef { .propId = "Profil",
      .name = "Profil",
      .description = "Configuration active : chaque profil garde son fournisseur, son URL, sa cle et son modele",
      .isUserEditable = 1,
      .type = MSGPI_SETTING_TYPE_INT,
      .intDef = { 0, static_cast<int>(data->values.size()) - 1, profileChoice_Get(), data->values.data(),
         &profileChoice_Get, &profileChoice_Set } });
}

// Provider dropdown: local servers found on this machine, hosted providers,
// and "custom" to keep a hand-typed id. Selecting one also sets its default
// API base URL when the field was empty or pointed at the previous default.
static std::vector<std::string> g_providerIds;
static std::vector<std::string> g_providerValues;
static std::string g_confProvider = "local";
static bool g_providerChoiceLoaded = false;

static void load_providers_for_settings(const iaassistant::Config& cfg)
{
   g_providerIds = iaassistant::known_providers();
   const auto add = [](const std::string& id) {
      if (id.empty() || id == "auto" || id == "custom")
         return;
      if (std::find(g_providerIds.begin(), g_providerIds.end(), id) == g_providerIds.end())
         g_providerIds.push_back(id);
   };
   for (const iaassistant::ModelSource& src : g_modelSources)
      add(iaassistant::normalize_provider(src.provider));
   for (const iaassistant::ProviderProfile& p : cfg.profiles)
      add(iaassistant::normalize_provider(p.provider));
   g_providerIds.push_back("custom");

   g_providerValues.clear();
   for (const std::string& id : g_providerIds) {
      if (id == "custom") {
         g_providerValues.push_back("custom — champ Provider");
         continue;
      }
      const std::string base = iaassistant::provider_default_base(id);
      g_providerValues.push_back(base.empty() ? id : id + " — " + base);
   }
   g_confProvider = iaassistant::normalize_provider(cfg.api_provider);
}

static int providerChoice_Get()
{
   const std::string current = g_providerChoiceLoaded
      ? iaassistant::normalize_provider(providerProp_Get() ? providerProp_Get() : "")
      : g_confProvider;
   for (size_t i = 0; i < g_providerIds.size(); ++i)
      if (g_providerIds[i] == current)
         return static_cast<int>(i);
   return static_cast<int>(g_providerIds.size()) - 1; // custom
}

static void providerChoice_Set(const int value)
{
   if (value < 0 || static_cast<size_t>(value) >= g_providerIds.size())
      return;
   const std::string id = g_providerIds[static_cast<size_t>(value)];
   if (id == "custom")
      return;

   const std::string config_path = iaassistant::Config::default_config_path();
   iaassistant::Config cfg = iaassistant::Config::load(config_path);
   if (!g_providerChoiceLoaded) {
      g_providerChoiceLoaded = true;
      // Registration push: the host sends the value stored last time.
      if (id == iaassistant::normalize_provider(cfg.api_provider))
         return;
   }
   if (id == iaassistant::normalize_provider(cfg.api_provider))
      return;

   store_fields_into(cfg);
   const std::string old_provider = cfg.api_provider;
   const std::string old_base = cfg.api_base_url;
   cfg.sync_active_profile();

   // Reuse the profile that already holds this provider; otherwise retarget the
   // active one so the user can type the key/URL of the new service.
   const iaassistant::ProviderProfile* match = nullptr;
   for (const iaassistant::ProviderProfile& p : cfg.profiles)
      if (iaassistant::normalize_provider(p.provider) == id) {
         match = &p;
         break;
      }
   if (match != nullptr) {
      cfg.use_profile(match->name);
      g_activeProfileName = cfg.active_profile;
   } else {
      cfg.api_provider = id;
      if (old_base.empty() || old_base == iaassistant::provider_default_base(old_provider))
         cfg.api_base_url = iaassistant::provider_default_base(id);
      // A default profile is named after its provider: rename it so the
      // "Profil" list keeps matching what it points at.
      if (cfg.active_profile == old_provider && old_provider != id) {
         bool name_free = true;
         for (const iaassistant::ProviderProfile& p : cfg.profiles)
            if (p.name == id)
               name_free = false;
         if (name_free) {
            for (iaassistant::ProviderProfile& p : cfg.profiles)
               if (p.name == cfg.active_profile) {
                  p.name = id;
                  break;
               }
            cfg.active_profile = id;
            g_activeProfileName = id;
            g_profileNames.clear();
            for (const iaassistant::ProviderProfile& p : cfg.profiles)
               g_profileNames.push_back(p.name);
            if (msgApi) {
               g_profileChoiceSuppress = true;
               msgApi->RegisterSetting(endpointId, buildProfileChoiceSetting());
               g_profileChoiceSuppress = false;
            }
         }
      }
      cfg.sync_active_profile();
   }
   cfg.save(config_path);

   providerProp_Set(cfg.api_provider.c_str());
   apiBaseProp_Set(cfg.api_base_url.c_str());
   apiKey_Set(cfg.api_key.c_str());
   modelProp_Set(cfg.model.c_str());
   reload_client_from_settings();
   notify("IA Assistant: fournisseur " + id + " ("
         + (cfg.api_base_url.empty() ? std::string("URL a renseigner") : cfg.api_base_url)
         + ") — renseignez la cle si le service en demande",
      7000);
}

static MsgSettingDef makeProviderChoiceSetting()
{
   std::vector<const char*> values;
   values.reserve(g_providerValues.size());
   for (const std::string& label : g_providerValues)
      values.push_back(label.c_str());
   static std::vector<const char*> stored;
   stored = values;
   MsgSettingDef def {
      .propId = "ProviderChoice",
      .name = "Fournisseur",
      .description = "Choisir un fournisseur (serveurs locaux detectes + services heberges) ; custom pour saisir un id",
      .isUserEditable = 1,
      .type = MSGPI_SETTING_TYPE_INT,
      .intDef = { 0, static_cast<int>(stored.size()) - 1, providerChoice_Get(), stored.data(),
         &providerChoice_Get, &providerChoice_Set }
   };
   return def;
}

// Models found on this machine (Ollama and every OpenAI-compatible server
// detected) plus the configured providers. Picking an entry fills "Model" and
// also sets the provider and API base URL of the server that serves it.
// Index 0 = custom value, index 1 = "auto" (server picks), then the models.
static int g_modelChoice = 0;
static bool g_modelChoiceLoaded = false;

static int modelChoice_Get()
{
   const char* current = modelProp_Get();
   if (current != nullptr) {
      const std::string model = current;
      if (model == "auto")
         return 1;
      for (size_t i = 2; i < g_modelSources.size(); ++i)
         if (g_modelSources[i].model == model)
            return static_cast<int>(i);
   }
   return 0;
}

// Point the active profile at the server that owns this model, creating a
// profile for that provider when none exists yet.
static void apply_model_source(const iaassistant::ModelSource& src)
{
   if (src.model == "auto") {
      modelProp_Set("auto");
      reload_client_from_settings();
      notify("IA Assistant: modele auto (le serveur choisit)", 5000);
      return;
   }
   const std::string config_path = iaassistant::Config::default_config_path();
   iaassistant::Config cfg = iaassistant::Config::load(config_path);
   const std::string provider = iaassistant::normalize_provider(src.provider);

   const iaassistant::ProviderProfile* match = nullptr;
   for (const iaassistant::ProviderProfile& p : cfg.profiles)
      if (iaassistant::normalize_provider(p.provider) == provider
         && (p.api_base_url.empty() ? iaassistant::provider_default_base(p.provider) : p.api_base_url)
            == src.base_url) {
         match = &p;
         break;
      }
   if (match == nullptr)
      for (const iaassistant::ProviderProfile& p : cfg.profiles)
         if (iaassistant::normalize_provider(p.provider) == provider) {
            match = &p;
            break;
         }

   if (match != nullptr && match->name != cfg.active_profile) {
      cfg.use_profile(match->name);
      g_activeProfileName = cfg.active_profile;
   } else if (match == nullptr) {
      iaassistant::ProviderProfile created;
      created.name = provider;
      created.provider = provider;
      cfg.profiles.push_back(created);
      cfg.active_profile = created.name;
      g_activeProfileName = created.name;
   }
   cfg.active_profile = g_activeProfileName;
   cfg.api_provider = provider;
   cfg.api_base_url = src.base_url;
   cfg.model = src.model;
   cfg.sync_active_profile();
   cfg.save(config_path);

   providerProp_Set(provider.c_str());
   apiBaseProp_Set(src.base_url.c_str());
   modelProp_Set(src.model.c_str());
   reload_client_from_settings();
   notify("IA Assistant: " + src.model + " via " + src.endpoint, 6000);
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
   if (value <= 0 || static_cast<size_t>(value) >= g_modelSources.size())
      return;
   apply_model_source(g_modelSources[static_cast<size_t>(value)]);
}

static MsgSettingDef* buildModelChoiceSetting()
{
   ChoiceData* data = newChoiceData();
   data->labels.push_back("Custom (champ Model)");
   data->labels.push_back("Auto (le serveur choisit)");
   for (const std::string& name : g_modelNames)
      data->labels.push_back(name);
   for (const std::string& label : data->labels)
      data->values.push_back(label.c_str());
   return retainDef(MsgSettingDef { .propId = "Models",
      .name = "Modèles détectés",
      .description = "Modèles disponibles sur cet ordinateur (le serveur est affiché) ; « Auto » laisse le plugin choisir",
      .isUserEditable = 1,
      .type = MSGPI_SETTING_TYPE_INT,
      // Default = index of the model currently in use, so the dropdown shows it
      .intDef = { 0, static_cast<int>(data->values.size()) - 1, modelChoice_Get(), data->values.data(),
         &modelChoice_Get, &modelChoice_Set } });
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
   const std::string key = apiKey_Get() ? apiKey_Get() : "";
   const std::string model = modelProp_Get() ? modelProp_Get() : "";
   const bool host_store_empty = provider == providerProp.stringDef.defVal && base.empty() && key.empty()
      && model == modelProp.stringDef.defVal;
   if (host_store_empty && cfg.api_provider != "local") {
      // Re-seed the settings from the profile so the UI shows the real values.
      providerProp_Set(cfg.api_provider.c_str());
      apiBaseProp_Set(cfg.api_base_url.c_str());
      apiKey_Set(cfg.api_key.c_str());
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

static std::string effective_base(const iaassistant::Config& cfg)
{
   return cfg.api_base_url.empty() ? iaassistant::provider_default_base(cfg.api_provider) : cfg.api_base_url;
}

// Rebuilds "Modèles détectés" from what the providers currently expose and
// re-registers it: the host copies the list when the setting is registered.
static void refresh_models_and_register()
{
   iaassistant::Config cfg = iaassistant::Config::load(iaassistant::Config::default_config_path());
   store_fields_into(cfg);
   g_modelSources.clear();
   g_modelSources.push_back({ "", "", "", "custom", "custom" });
   g_modelSources.push_back({ "auto", "", "", "auto", "auto" });
   g_modelNames.clear();
   for (const iaassistant::ModelSource& src : iaassistant::discover_models(cfg)) {
      g_modelSources.push_back(src);
      g_modelNames.push_back(src.model + " — " + src.short_endpoint);
   }
   if (msgApi) {
      g_modelChoiceSuppress = true;
      msgApi->RegisterSetting(endpointId, buildModelChoiceSetting());
      g_modelChoiceSuppress = false;
   }
   LPI_LOGI_CPP("IA Assistant: liste des modèles rafraichie (" + std::to_string(g_modelNames.size())
      + " modele(s))");
}

static void on_key_validated(void*)
{
   if (!g_alive.load())
      return;
   refresh_models_and_register();
   notify("IA Assistant: cle validee — " + std::to_string(g_modelNames.size())
         + " modele(s) detecte(s), liste mise a jour",
      9000);
}

// Called when the API key field changes: test the endpoint, then refresh the
// model list so the dropdown shows what this provider really offers.
void test_connection_async()
{
   if (!g_alive.load() || g_keyTestRunning.exchange(true))
      return;

   // Persist the key first so discovery probes the provider with it.
   {
      iaassistant::Config cfg = iaassistant::Config::load(iaassistant::Config::default_config_path());
      store_fields_into(cfg);
      cfg.sync_active_profile();
      cfg.save(iaassistant::Config::default_config_path());
      g_config = std::make_unique<iaassistant::Config>(cfg);
      g_client = iaassistant::create_client(*g_config);
   }
   const iaassistant::Config cfg = *g_config;
   std::thread([cfg]() {
      struct Guard {
         ~Guard() { g_keyTestRunning = false; }
      } guard;

      const std::string provider = iaassistant::normalize_provider(cfg.api_provider);
      const std::string base = effective_base(cfg);
      if (base.empty()) {
         if (g_alive.load())
            notify("IA Assistant: test impossible, API Base URL vide", 8000);
         return;
      }
      const bool local = provider == "local";
      const iaassistant::HttpResult res = local ? iaassistant::http_get(base + "/api/tags", 8)
                                                : iaassistant::http_get(base + "/models", 8, cfg.api_key);
      std::string error;
      int count = 0;
      if (res.body.empty()) {
         error = res.error.empty() ? std::string("aucune reponse") : res.error;
      } else {
         try {
            const auto json = nlohmann::json::parse(res.body);
            if (json.contains("error")) {
               const auto& e = json["error"];
               error = e.is_string() ? e.get<std::string>() : e.value("message", std::string("erreur"));
            } else if (json.contains("data") && json["data"].is_array()) {
               count = static_cast<int>(json["data"].size());
            } else if (json.contains("models") && json["models"].is_array()) {
               count = static_cast<int>(json["models"].size());
            }
         } catch (...) {
            error = "reponse non JSON";
         }
      }
      if (!g_alive.load())
         return;
      if (!error.empty()) {
         notify("IA Assistant: connexion refusee (" + error + ")", 12000);
         return;
      }
      if (count == 0) {
         notify("IA Assistant: connexion OK mais aucun modele propose", 9000);
         return;
      }
      if (msgApi)
         msgApi->RunOnMainThread(endpointId, 0.0, on_key_validated, nullptr);
   }).detach();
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
   // Nothing to analyse (editor opened on the blank template, table not loaded yet): stay quiet
   if (path.empty()) {
      g_analyze_running = false;
      return;
   }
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
      const std::string report
         = iaassistant::write_table_report(path, analysis, client->provider_name(), result);
      if (!g_alive.load())
         return;
      if (!report.empty())
         notify("IA Assistant: rapport ecrit " + report, 9000);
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
   g_modelSources.clear();
   // Index 0 = custom value, index 1 = auto; both are placeholders.
   g_modelSources.push_back({ "", "", "", "custom", "custom" });
   g_modelSources.push_back({ "auto", "", "", "auto", "auto" });
   g_modelNames.clear();
   std::set<std::string> endpoints;
   for (const iaassistant::ModelSource& src : iaassistant::discover_models(boot)) {
      // Label shows where the model lives: several servers expose the same names.
      g_modelNames.push_back(src.model + " — " + src.short_endpoint);
      endpoints.insert(src.endpoint);
      g_modelSources.push_back(src);
   }
   load_providers_for_settings(boot);
   LPI_LOGI_CPP("IA Assistant: " + std::to_string(g_modelNames.size()) + " modèle(s) sur "
      + std::to_string(endpoints.size()) + " serveur(s), profil actif " + boot.active_profile + " ("
      + boot.api_provider + ")");

   msgApi->RegisterSetting(endpointId, buildProfileChoiceSetting());
   static MsgSettingDef providerChoiceProp = makeProviderChoiceSetting();
   msgApi->RegisterSetting(endpointId, &providerChoiceProp);
   msgApi->RegisterSetting(endpointId, &providerProp);
   msgApi->RegisterSetting(endpointId, &apiBaseProp);
   msgApi->RegisterSetting(endpointId, &apiKeyProp);
   msgApi->RegisterSetting(endpointId, &modelProp);
   msgApi->RegisterSetting(endpointId, buildModelChoiceSetting());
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
