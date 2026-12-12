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

MSGPI_STRING_VAL_SETTING(providerProp, "Provider", "AI Provider",
   "local | freellmapi | fcc | openai", true, "local", 64);
MSGPI_STRING_VAL_SETTING(apiBaseProp, "ApiBaseUrl", "API Base URL",
   "Empty = provider default (Ollama http://127.0.0.1:11434)", true, "", 512);
MSGPI_STRING_VAL_SETTING(apiKeyProp, "ApiKey", "API Key",
   "Optional for local Ollama", true, "", 512);
MSGPI_STRING_VAL_SETTING(modelProp, "Model", "Model name",
   "e.g. llama3.1:latest", true, "llama3.1:latest", 128);
MSGPI_BOOL_VAL_SETTING(autoAnalyzeProp, "AutoAnalyze", "Analyze table on game start",
   "Runs AI analysis in background when a table starts (does not block launch)", true, false);

void reload_client_from_settings()
{
   iaassistant::Config cfg = iaassistant::Config::load(iaassistant::Config::default_config_path());
   if (providerProp_Get() && *providerProp_Get())
      cfg.api_provider = providerProp_Get();
   if (apiBaseProp_Get())
      cfg.api_base_url = apiBaseProp_Get();
   if (apiKeyProp_Get())
      cfg.api_key = apiKeyProp_Get();
   if (modelProp_Get() && *modelProp_Get())
      cfg.model = modelProp_Get();
   // Prefer snappy local defaults even if an old conf still has huge timeouts
   if (cfg.api_provider == "local" || cfg.api_provider.empty()) {
      if (cfg.timeout_seconds > 120)
         cfg.timeout_seconds = 120;
      if (cfg.max_tokens > 384)
         cfg.max_tokens = 384;
   }
   g_config = std::make_unique<iaassistant::Config>(cfg);
   g_client = iaassistant::create_client(*g_config);
   cfg.save(iaassistant::Config::default_config_path());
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
      if (analysis.elements.empty() && path.empty()) {
         if (g_alive.load())
            notify("IA Assistant: no table loaded");
         return;
      }

      iaassistant::AIResult result = client->analyze_table(analysis);
      if (!g_alive.load())
         return;

      if (!result.success) {
         notify(std::string("IA Assistant error: ") + result.error_message, 10000);
         return;
      }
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

   msgApi->RegisterSetting(endpointId, &providerProp);
   msgApi->RegisterSetting(endpointId, &apiBaseProp);
   msgApi->RegisterSetting(endpointId, &apiKeyProp);
   msgApi->RegisterSetting(endpointId, &modelProp);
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
