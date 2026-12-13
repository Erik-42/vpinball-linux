// license:GPLv3+
// Local AI endpoint discovery: finds Ollama and OpenAI-compatible servers
// running on this machine so the settings can list every model available,
// not just the ones of the active profile.

#pragma once

#include "common.h"

#include <string>
#include <vector>

namespace iaassistant {

struct LocalEndpoint {
   std::string name;     // "ollama", "fcc", "lmstudio", "custom:3111"
   std::string provider; // value for Config::api_provider
   std::string base_url; // http://127.0.0.1:PORT (…/v1 for OpenAI-compatible)
   std::vector<std::string> models;
};

// One selectable model plus the endpoint that serves it, so choosing a model
// can also set the provider and the API base URL.
struct ModelSource {
   std::string model;
   std::string provider;
   std::string base_url;
   std::string endpoint;       // "fcc (127.0.0.1:8082/v1)"
   std::string short_endpoint; // "fcc", "local", "custom:3111"
};

// Probes the known local AI ports, then the other listening ports of the
// machine (bounded by a global time budget).
std::vector<LocalEndpoint> discover_local_endpoints(int timeout_seconds = 1);

// Every model reachable from this machine: active profile first, then local
// servers, then the other configured profiles (remote ones only with a key).
std::vector<ModelSource> discover_models(const Config& config, int timeout_seconds = 1);

} // namespace iaassistant
