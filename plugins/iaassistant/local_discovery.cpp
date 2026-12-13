// license:GPLv3+
// Local AI endpoint discovery (see local_discovery.h).

#include "local_discovery.h"

#include "http_util.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <set>
#include <sstream>

namespace iaassistant {
namespace {

// Ports used by well known local AI servers. `ollama` speaks the native API,
// the others expose an OpenAI-compatible `/v1/models`.
struct KnownPort {
   int port;
   const char* name;
   const char* provider;
   bool ollama;
};

const KnownPort KNOWN_PORTS[] = {
   { 11434, "ollama", "local", true },
   { 8082, "fcc", "fcc", false }, // free-claude-code
   { 3001, "freellmapi", "freellmapi", false },
   { 1234, "lmstudio", "lmstudio", false },
   { 8080, "llamacpp", "llamacpp", false },
   { 8000, "vllm", "vllm", false },
   { 5000, "textgen", "textgen", false },
   { 5001, "kobold", "kobold", false },
   { 1337, "jan", "jan", false },
   { 4891, "gpt4all", "gpt4all", false },
   { 3000, "openwebui", "openwebui", false },
   { 30000, "sglang", "sglang", false },
};

constexpr size_t MAX_CUSTOM_PORTS = 8;
constexpr size_t MAX_MODELS = 2000; // safety valve only
constexpr int TOTAL_BUDGET_MS = 3000;

// Well known non-AI services: probing them only costs the request timeout.
const int SKIP_PORTS[] = { 22, 53, 111, 631, 3306, 5432, 5433, 6379, 9665, 9666, 27017 };

std::string trim_slash(std::string base)
{
   while (!base.empty() && base.back() == '/')
      base.pop_back();
   return base;
}

// Listening TCP ports, read straight from /proc/net/tcp (no shell, no delay).
std::set<int> listening_ports()
{
   std::set<int> ports;
   for (const char* path : { "/proc/net/tcp", "/proc/net/tcp6" }) {
      std::ifstream in(path);
      std::string line;
      std::getline(in, line); // header
      while (std::getline(in, line)) {
         std::istringstream is(line);
         std::string sl, local, remote, state;
         if (!(is >> sl >> local >> remote >> state))
            continue;
         if (state != "0A") // TCP_LISTEN
            continue;
         const size_t colon = local.rfind(':');
         if (colon == std::string::npos)
            continue;
         try {
            ports.insert(static_cast<int>(std::stoul(local.substr(colon + 1), nullptr, 16)));
         } catch (...) {
         }
      }
   }
   return ports;
}

bool is_skipped_port(const int port)
{
   for (const int p : SKIP_PORTS)
      if (p == port)
         return true;
   return false;
}

bool is_known_port(const int port)
{
   for (const KnownPort& k : KNOWN_PORTS)
      if (k.port == port)
         return true;
   return false;
}

std::vector<std::string> parse_ollama_models(const std::string& body)
{
   std::vector<std::string> out;
   try {
      const auto json = nlohmann::json::parse(body);
      if (json.contains("models") && json["models"].is_array())
         for (const auto& model : json["models"])
            if (model.contains("name") && model["name"].is_string())
               out.push_back(model["name"].get<std::string>());
   } catch (...) {
   }
   return out;
}

std::vector<std::string> parse_openai_models(const std::string& body)
{
   std::vector<std::string> out;
   try {
      const auto json = nlohmann::json::parse(body);
      if (json.contains("data") && json["data"].is_array())
         for (const auto& model : json["data"])
            if (model.contains("id") && model["id"].is_string())
               out.push_back(model["id"].get<std::string>());
   } catch (...) {
   }
   return out;
}

// Friendly ids first (aggregators expose hundreds of "vendor/model" aliases).
void sort_models(std::vector<std::string>& models)
{
   std::sort(models.begin(), models.end(), [](const std::string& a, const std::string& b) {
      const auto slash_a = std::count(a.begin(), a.end(), '/');
      const auto slash_b = std::count(b.begin(), b.end(), '/');
      if (slash_a != slash_b)
         return slash_a < slash_b;
      return a < b;
   });
   models.erase(std::unique(models.begin(), models.end()), models.end());
}

LocalEndpoint probe(int port, const char* name, const char* provider, bool ollama, int timeout)
{
   LocalEndpoint ep;
   ep.name = name;
   ep.provider = provider;
   if (ollama) {
      ep.base_url = "http://127.0.0.1:" + std::to_string(port);
      const HttpResult tags = http_get(ep.base_url + "/api/tags", timeout);
      if (!tags.body.empty())
         ep.models = parse_ollama_models(tags.body);
      return ep;
   }
   ep.base_url = "http://127.0.0.1:" + std::to_string(port) + "/v1";
   const HttpResult models = http_get(ep.base_url + "/models", timeout);
   if (!models.body.empty())
      ep.models = parse_openai_models(models.body);
   return ep;
}

LocalEndpoint probe_url(const std::string& base_url, const std::string& provider, const std::string& name,
   const std::string& api_key, int timeout)
{
   LocalEndpoint ep;
   ep.name = name;
   ep.provider = provider;
   ep.base_url = trim_slash(base_url);
   if (ep.base_url.empty())
      return ep;
   // Ollama keeps its native API on the bare origin; profiles may point at /v1.
   const bool ollama = provider == "local" && ep.base_url.find("/v1") == std::string::npos;
   const HttpResult res = ollama ? http_get(ep.base_url + "/api/tags", timeout)
                                 : http_get(ep.base_url + "/models", timeout, api_key);
   if (!res.body.empty())
      ep.models = ollama ? parse_ollama_models(res.body) : parse_openai_models(res.body);
   return ep;
}

} // namespace

std::vector<LocalEndpoint> discover_local_endpoints(int timeout_seconds)
{
   std::vector<LocalEndpoint> found;
   const std::set<int> listening = listening_ports();
   const auto started = std::chrono::steady_clock::now();
   const auto elapsed_ms = [&started] {
      return static_cast<int>(
         std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - started).count());
   };

   for (const KnownPort& k : KNOWN_PORTS) {
      if (listening.find(k.port) == listening.end())
         continue;
      if (elapsed_ms() > TOTAL_BUDGET_MS)
         break;
      LocalEndpoint ep = probe(k.port, k.name, k.provider, k.ollama, timeout_seconds);
      if (!ep.models.empty()) {
         sort_models(ep.models);
         found.push_back(ep);
      }
   }

   // Non standard ports: probe the remaining listening ports as OpenAI-compatible.
   size_t custom = 0;
   for (const int port : listening) {
      if (custom >= MAX_CUSTOM_PORTS || elapsed_ms() > TOTAL_BUDGET_MS)
         break;
      if (port < 1024 || port > 65535 || is_known_port(port) || is_skipped_port(port))
         continue;
      ++custom;
      const std::string name = "custom:" + std::to_string(port);
      LocalEndpoint ep = probe(port, name.c_str(), name.c_str(), false, timeout_seconds);
      if (!ep.models.empty()) {
         sort_models(ep.models);
         found.push_back(ep);
      }
   }
   return found;
}

std::vector<ModelSource> discover_models(const Config& config, int timeout_seconds)
{
   std::vector<LocalEndpoint> endpoints;
   const auto add = [&endpoints](const LocalEndpoint& ep) {
      if (ep.models.empty())
         return;
      for (const LocalEndpoint& existing : endpoints)
         if (existing.base_url == ep.base_url)
            return;
      endpoints.push_back(ep);
   };

   // 1. Active profile first: its server is the one the user is working with.
   if (const ProviderProfile* active = config.profile(config.active_profile)) {
      std::string base = active->api_base_url.empty() ? provider_default_base(active->provider) : active->api_base_url;
      add(probe_url(base, active->provider, active->name, active->api_key, timeout_seconds));
   }

   // 2. Servers found on this machine.
   if (config.discover_local)
      for (const LocalEndpoint& ep : discover_local_endpoints(timeout_seconds))
         add(ep);

   // 3. Other configured profiles (remote ones need a key).
   const auto started = std::chrono::steady_clock::now();
   for (const ProviderProfile& p : config.profiles) {
      if (p.name == config.active_profile)
         continue;
      const bool is_local = p.api_base_url.find("127.0.0.1") != std::string::npos
         || p.api_base_url.find("localhost") != std::string::npos;
      if (!p.api_key.empty() || is_local || p.api_base_url.empty()) {
         const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - started);
         if (elapsed.count() > TOTAL_BUDGET_MS)
            break;
         std::string base = p.api_base_url.empty() ? provider_default_base(p.provider) : p.api_base_url;
         add(probe_url(base, p.provider, p.name, p.api_key, timeout_seconds));
      }
   }

   std::vector<ModelSource> out;
   std::set<std::string> seen; // model + endpoint: the same name may exist on two servers
   for (const LocalEndpoint& ep : endpoints) {
      const std::string host_port = ep.base_url.substr(ep.base_url.find("//") + 2);
      for (const std::string& model : ep.models) {
         if (out.size() >= MAX_MODELS)
            break;
         if (!seen.insert(model + '\n' + ep.base_url).second)
            continue;
         out.push_back({ model, ep.provider, ep.base_url, ep.name + " (" + host_port + ")", ep.name });
      }
   }
   return out;
}

} // namespace iaassistant
