// license:GPLv3+
// IA Assistant — AI HTTP clients (Linux: curl CLI, no libcurl-dev required)

#include "common.h"
#include "http_util.h"
#include "local_discovery.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <sstream>
#include <sys/wait.h>
#include <unistd.h>

namespace iaassistant {
namespace {

void stop_local_model(const std::string& model)
{
   if (model.empty())
      return;
   // Aborted curls leave llama-server busy (np=1); stop frees the slot for the next call.
   const std::string cmd = "ollama stop " + shell_quote(model) + " >/dev/null 2>&1";
   const int rc = system(cmd.c_str());
   (void)rc;
}

HttpResult http_post_json(const std::string& url, const std::string& json_body, const std::string& api_key, int timeout_seconds)
{
   namespace fs = std::filesystem;
   HttpResult out;
   const fs::path tmp = fs::temp_directory_path() / ("iaassistant-" + std::to_string(getpid()) + ".json");
   const fs::path errf = fs::temp_directory_path() / ("iaassistant-" + std::to_string(getpid()) + ".err");
   {
      std::ofstream ofs(tmp, std::ios::binary);
      ofs << json_body;
   }

   std::ostringstream cmd;
   cmd << "curl -sS --max-time " << timeout_seconds
       << " -X POST -H " << shell_quote("Content-Type: application/json");
   if (!api_key.empty())
      cmd << " -H " << shell_quote("Authorization: Bearer " + api_key);
   cmd << " --data-binary @" << shell_quote(tmp.string())
       << ' ' << shell_quote(url)
       << " 2>" << shell_quote(errf.string());

   FILE* pipe = popen(cmd.str().c_str(), "r");
   if (!pipe) {
      fs::remove(tmp);
      fs::remove(errf);
      out.error = "popen(curl) failed";
      return out;
   }
   std::array<char, 4096> buf {};
   while (fgets(buf.data(), static_cast<int>(buf.size()), pipe))
      out.body += buf.data();
   out.curl_exit = pclose(pipe);
   if (WIFEXITED(out.curl_exit))
      out.curl_exit = WEXITSTATUS(out.curl_exit);

   std::string err;
   {
      std::ifstream efs(errf);
      err.assign(std::istreambuf_iterator<char>(efs), std::istreambuf_iterator<char>());
   }
   fs::remove(tmp);
   fs::remove(errf);

   if (out.body.empty()) {
      if (!err.empty())
         out.error = err;
      else if (out.curl_exit == 28)
         out.error = "curl timeout (model busy/cold?). Warm with: ollama run " + std::string("llama3.1:latest");
      else if (out.curl_exit != 0)
         out.error = "curl exit " + std::to_string(out.curl_exit);
      else
         out.error = ERR_CONNECTION_FAILED;
   }
   return out;
}

std::string summarize_elements(const TableAnalysis& analysis, size_t max_items = 24)
{
   std::ostringstream prompt;
   prompt << "Elements (" << analysis.elements.size() << " total";
   if (analysis.elements.size() > max_items)
      prompt << ", showing " << max_items;
   prompt << "):\n";

   auto interesting = [](TableElement::Type t) {
      using T = TableElement::Type;
      return t == T::BUMPER || t == T::FLIPPER || t == T::TARGET || t == T::DRAIN
         || t == T::KICKER || t == T::TRIGGER || t == T::LIGHT || t == T::DECAL || t == T::TEXTBOX;
   };

   size_t n = 0;
   for (const auto& elem : analysis.elements) {
      if (!interesting(elem.type))
         continue;
      prompt << "- " << elem.name << " [" << (elem.type_name.empty() ? "?" : elem.type_name) << "]";
      if (elem.x != 0.f || elem.y != 0.f)
         prompt << " at (" << elem.x << ", " << elem.y << ")";
      prompt << "\n";
      if (++n >= max_items)
         return prompt.str();
   }
   for (const auto& elem : analysis.elements) {
      if (interesting(elem.type))
         continue;
      prompt << "- " << elem.name << " [" << (elem.type_name.empty() ? "?" : elem.type_name) << "]\n";
      if (++n >= max_items)
         break;
   }
   return prompt.str();
}

std::string table_header(const TableAnalysis& analysis)
{
   std::ostringstream out;
   const std::string name = analysis.name.empty() ? analysis.filename : analysis.name;
   out << "Table: " << name;
   if (!analysis.version.empty())
      out << " v" << analysis.version;
   if (!analysis.author.empty())
      out << " by " << analysis.author;
   if (!analysis.format.empty())
      out << " [" << analysis.format << "]";
   out << "\n";
   if (!analysis.description.empty()) {
      // Metadata often contains a changelog: keep one readable line for the prompt.
      std::string description;
      bool space = false;
      for (const char c : analysis.description) {
         const bool isSpace = (c == '\r' || c == '\n' || c == '\t' || c == ' ');
         if (isSpace) {
            space = !description.empty();
         } else {
            if (space) {
               description += ' ';
               space = false;
            }
            description += c;
         }
      }
      if (description.size() > 200)
         description = description.substr(0, 197) + "...";
      out << "Description: " << description << "\n";
   }
   if (analysis.image_count || analysis.sound_count || analysis.collection_count)
      out << "Assets: " << analysis.image_count << " images, " << analysis.sound_count
          << " sounds, " << analysis.collection_count << " collections\n";
   if (analysis.script_protected)
      out << "Script: protected/encrypted (content unavailable)\n";
   else if (analysis.script_line_count)
      out << "Script: " << analysis.script_line_count << " lines\n";
   return out.str();
}

std::string elements_by_type(const TableAnalysis& analysis)
{
   std::map<std::string, int> counts;
   for (const auto& elem : analysis.elements)
      ++counts[elem.type_name.empty() ? std::string("Other") : elem.type_name];

   std::vector<std::pair<std::string, int>> sorted(counts.begin(), counts.end());
   std::sort(sorted.begin(), sorted.end(),
      [](const auto& a, const auto& b) { return a.second > b.second; });

   std::ostringstream out;
   out << "Elements: " << analysis.elements.size() << " (";
   size_t shown = 0;
   for (const auto& [type, count] : sorted) {
      if (shown++ >= 8)
         break;
      if (shown > 1)
         out << ", ";
      out << type << " " << count;
   }
   out << ")\n";
   return out.str();
}

std::string script_excerpt(const TableAnalysis& analysis, size_t max_chars)
{
   if (analysis.scripts.empty())
      return {};
   std::string out;
   bool truncated = false;
   for (const auto& line : analysis.scripts) {
      if (out.size() + line.size() + 1 > max_chars) {
         truncated = true;
         break;
      }
      if (!out.empty())
         out += '\n';
      out += line;
   }
   if (truncated)
      out += "\n' [… script tronqué]";
   return out;
}

std::string build_table_prompt(const TableAnalysis& analysis, const std::string& question, size_t script_budget)
{
   std::ostringstream prompt;
   prompt << question << "\n\n"
          << table_header(analysis)
          << elements_by_type(analysis)
          << summarize_elements(analysis, 16);
   const std::string script = script_excerpt(analysis, script_budget);
   if (!script.empty())
      prompt << "\nScript VBS (extrait):\n```vbs\n" << script << "\n```\n";
   return prompt.str();
}

bool is_auto_model(const std::string& model)
{
   std::string m = model;
   while (!m.empty() && (m.front() == ' ' || m.front() == '\t'))
      m.erase(m.begin());
   while (!m.empty() && (m.back() == ' ' || m.back() == '\t'))
      m.pop_back();
   std::transform(m.begin(), m.end(), m.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
   return m == "auto" || m == "automatic" || m == "defaut" || m == "défaut";
}

// Cheap/fast chat models first, embeddings and media models excluded.
int auto_model_score(const std::string& name)
{
   std::string n = name;
   std::transform(n.begin(), n.end(), n.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
   for (const char* skip : { "embed", "whisper", "tts", "speech", "rerank", "moderation", "diffus", "flux", "sdxl",
            "stable-", "clip", "bge", "gte-", "minilm", "guard", "sora", "veo", "image" })
      if (n.find(skip) != std::string::npos)
         return -1000;

   int score = 0;
   if (n.find('/') != std::string::npos)
      score -= 100; // vendor/model alias: prefer the short stable id
   if (n.find("haiku") != std::string::npos)
      score += 80;
   if (n.find("flash") != std::string::npos)
      score += 70;
   if (n.find("mini") != std::string::npos)
      score += 60;
   if (n.find("instant") != std::string::npos)
      score += 55;
   if (n.find("turbo") != std::string::npos)
      score += 45;
   if (n.find("sonnet") != std::string::npos)
      score += 40;
   if (n.find("gpt-oss") != std::string::npos)
      score += 30;
   for (const char* small : { ":1b", ":3b", ":4b", ":7b", ":8b", "-1b", "-3b", "-4b", "-7b", "-8b", "3b", "4b", "7b", "8b" })
      if (n.find(small) != std::string::npos) {
         score += 25;
         break;
      }
   if (n.find("llama") != std::string::npos || n.find("mistral") != std::string::npos
      || n.find("qwen") != std::string::npos || n.find("deepseek-chat") != std::string::npos)
      score += 20;
   if (n.find("opus") != std::string::npos)
      score += 10;
   return score;
}

std::string pick_auto_model(const std::vector<std::string>& names)
{
   std::string best;
   int best_score = -10000;
   for (const std::string& name : names) {
      const int score = auto_model_score(name);
      if (score < 0)
         continue;
      if (best.empty() || score > best_score || (score == best_score && name.size() < best.size())
         || (score == best_score && name.size() == best.size() && name < best)) {
         best = name;
         best_score = score;
      }
   }
   return best;
}

// "auto" → pick a model from the provider's own catalogue (cached per endpoint).
std::string resolve_auto_model(const std::string& provider, const std::string& base, const std::string& api_key)
{
   const std::string key = provider + '|' + base;
   {
      static std::mutex cache_mutex;
      static std::map<std::string, std::string> cache;
      std::lock_guard<std::mutex> lock(cache_mutex);
      const auto it = cache.find(key);
      if (it != cache.end())
         return it->second;
   }

   std::vector<std::string> names;
   if (provider == "local" || base.find("/v1") == std::string::npos) {
      const HttpResult res = http_get(base + "/api/tags", 4);
      if (!res.body.empty())
         try {
            const auto json = nlohmann::json::parse(res.body);
            if (json.contains("models") && json["models"].is_array())
               for (const auto& model : json["models"])
                  if (model.contains("name") && model["name"].is_string())
                     names.push_back(model["name"].get<std::string>());
         } catch (const std::exception&) {
         }
   }
   if (names.empty()) {
      const HttpResult res = http_get(base + "/models", 4, api_key);
      if (!res.body.empty())
         try {
            const auto json = nlohmann::json::parse(res.body);
            if (json.contains("data") && json["data"].is_array())
               for (const auto& model : json["data"])
                  if (model.contains("id") && model["id"].is_string())
                     names.push_back(model["id"].get<std::string>());
         } catch (const std::exception&) {
         }
   }

   const std::string picked = pick_auto_model(names);
   {
      static std::mutex cache_mutex;
      static std::map<std::string, std::string> cache;
      std::lock_guard<std::mutex> lock(cache_mutex);
      cache[key] = picked;
   }
   return picked;
}

std::string chat_completions_url(const Config& cfg, const std::string& default_base)
{
   std::string base = cfg.api_base_url.empty() ? default_base : cfg.api_base_url;
   while (!base.empty() && base.back() == '/')
      base.pop_back();
   if (base.find("/chat/completions") != std::string::npos)
      return base;
   return base + "/chat/completions";
}

AIResult parse_ai_response(const HttpResult& http)
{
   AIResult result;
   if (http.body.empty()) {
      result.error_message = http.error.empty() ? ERR_CONNECTION_FAILED : http.error;
      return result;
   }
   try {
      auto json_resp = nlohmann::json::parse(http.body);
      if (json_resp.contains("error")) {
         result.error_message = json_resp["error"].is_string()
            ? json_resp["error"].get<std::string>()
            : json_resp["error"].dump();
         return result;
      }
      if (json_resp.contains("choices") && !json_resp["choices"].empty()) {
         result.success = true;
         result.response = json_resp["choices"][0]["message"]["content"].get<std::string>();
         result.metadata = json_resp;
         return result;
      }
      if (json_resp.contains("message") && json_resp["message"].contains("content")) {
         result.success = true;
         result.response = json_resp["message"]["content"].get<std::string>();
         result.metadata = json_resp;
         return result;
      }
      // Ollama /api/generate
      if (json_resp.contains("response") && json_resp["response"].is_string()) {
         result.success = true;
         result.response = json_resp["response"].get<std::string>();
         result.metadata = json_resp;
         return result;
      }
      result.error_message = "Invalid response format: " + http.body.substr(0, 200);
   } catch (const std::exception& e) {
      result.error_message = std::string("Parse error: ") + e.what();
   }
   return result;
}

class OpenAICompatClient : public IClientAI {
protected:
   Config config_;
   std::string default_base_;
   std::string name_;

   std::string local_base() const
   {
      std::string base = config_.api_base_url.empty() ? "http://127.0.0.1:11434" : config_.api_base_url;
      while (!base.empty() && base.back() == '/')
         base.pop_back();
      return base;
   }

   AIResult ensure_local_reachable() const
   {
      AIResult r;
      if (name_ != "local") {
         r.success = true;
         return r;
      }
      const HttpResult ping = http_get(local_base() + "/api/tags", 3);
      if (ping.body.empty()) {
         r.error_message = std::string("Ollama unreachable at ") + local_base()
            + " — start it with: ollama serve ("
            + (ping.error.empty() ? ERR_CONNECTION_FAILED : ping.error) + ")";
         return r;
      }
      r.success = true;
      return r;
   }

public:
   OpenAICompatClient(const Config& config, std::string name, std::string default_base)
      : config_(config), default_base_(std::move(default_base)), name_(std::move(name))
   {
   }

   std::string provider_name() const override { return name_; }

   bool is_configured() const override
   {
      // Everything except OpenAI is reachable without a key on this machine
      // (local servers, fcc, freellmapi, discovered custom endpoints).
      if (name_ == "openai")
         return !config_.api_key.empty();
      return true;
   }

   AIResult call(const std::string& prompt) override
   {
      if (!is_configured()) {
         AIResult r;
         r.error_message = ERR_NOT_CONFIGURED;
         return r;
      }

      if (AIResult reach = ensure_local_reachable(); !reach.success)
         return reach;

      const std::string base = config_.api_base_url.empty() ? default_base_ : config_.api_base_url;
      if (name_ != "local" && base.empty()) {
         AIResult r;
         r.error_message = "API base URL missing for provider " + name_;
         return r;
      }

      const int timeout = config_.timeout_seconds > 0 ? config_.timeout_seconds : 180;
      const int predict = (name_ == "local")
         ? std::min(std::max(config_.max_tokens, 128), 192)
         : config_.max_tokens;

      std::string model = config_.model.empty() ? "auto" : config_.model;
      if (is_auto_model(model)) {
         const std::string auto_base = name_ == "local" ? local_base() : base;
         model = resolve_auto_model(name_, auto_base, config_.api_key);
         if (model.empty()) {
            AIResult r;
            r.error_message = "No model available for provider " + name_
               + " (set Model explicitly or start the server)";
            return r;
         }
      }

      nlohmann::json payload = {
         { "model", model },
         { "messages", nlohmann::json::array({ { { "role", "user" }, { "content", prompt } } }) },
         { "max_tokens", predict },
         { "temperature", config_.temperature }
      };

      // Local Ollama: /api/generate is the most reliable path on CPU/GPU mixed hosts.
      // /api/chat can stall; /v1 also queues behind a stuck runner (np=1).
      std::string url;
      std::string body = payload.dump();
      if (name_ == "local") {
         const std::string base = local_base();
         if (base.find("/v1") != std::string::npos) {
            url = chat_completions_url(config_, base);
         } else {
            url = base + "/api/generate";
            nlohmann::json ollama = {
               { "model", model },
               { "stream", false },
               { "keep_alive", "30m" },
               { "prompt", prompt },
               { "options", {
                  { "temperature", config_.temperature },
                  { "num_predict", predict },
                  { "num_ctx", 4096 }
               } }
            };
            body = ollama.dump();
         }
      } else {
         url = chat_completions_url(config_, default_base_);
      }

      HttpResult http = http_post_json(url, body, config_.api_key, timeout);
      if (name_ == "local" && http.body.empty() && http.curl_exit == 28)
         stop_local_model(model);
      AIResult result = parse_ai_response(http);
      result.model = model;
      return result;
   }

   AIResult analyze_table(const TableAnalysis& analysis) override
   {
      const bool local = (name_ == "local");
      const std::string question =
         "Tu es un assistant expert Visual Pinball X pour le developpement de tables.\n"
         "Reponds en francais, "
         + std::string(local ? "3 puces courtes (20 mots max chacune)" : "5 puces courtes") + ".\n"
         "Analyse cette table: coherence du layout, gameplay, points faibles du script.";
      return call(build_table_prompt(analysis, question, local ? 900 : 8000));
   }

   AIResult generate_elements(const GenerationOptions& options) override
   {
      std::ostringstream prompt;
      prompt << "Generate Visual Pinball X table element suggestions as JSON.\n"
             << "Manufacturer: " << options.manufacturer << "\n"
             << "Theme: " << options.theme << "\n"
             << "Difficulty: " << static_cast<int>(options.difficulty) << "\n"
             << "Return JSON: {\"elements\":[{\"type\":\"bumper\",\"name\":\"...\",\"x\":0,\"y\":0}]}\n";
      AIResult result = call(prompt.str());
      if (result.success) {
         try {
            result.metadata = nlohmann::json::parse(result.response);
         } catch (...) {
         }
      }
      return result;
   }

   AIResult suggest_improvements(const TableAnalysis& analysis) override
   {
      const bool local = (name_ == "local");
      const std::string question =
         "Tu es un expert Visual Pinball qui aide a developper des tables.\n"
         "Donne "
         + std::string(local ? "3" : "5")
         + " ameliorations concretes (layout, gameplay, script), puces courtes "
           "(20 mots max), en francais, sans poser de question.";
      return call(build_table_prompt(analysis, question, local ? 900 : 8000));
   }
};

} // namespace

std::string table_prompt_preview(const TableAnalysis& analysis, bool local)
{
   const std::string question =
      "Tu es un assistant expert Visual Pinball X pour le developpement de tables.\n"
      "Reponds en francais, "
      + std::string(local ? "3 puces courtes (20 mots max chacune)" : "5 puces courtes") + ".\n"
      "Analyse cette table: coherence du layout, gameplay, points faibles du script.";
   return build_table_prompt(analysis, question, local ? 900 : 8000);
}

std::string normalize_provider(const std::string& provider)
{
   std::string p;
   for (char c : provider) {
      if (c == '_' || c == ' ')
         p += '-';
      else
         p += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
   }
   if (p.empty() || p == "ollama" || p == "llama" || p == "locale")
      return "local";
   if (p == "free-claude-code" || p == "freeclaudecode" || p == "claude-code" || p == "fcc"
      || p == "free-claude" || p == "fcc-server")
      return "fcc";
   if (p == "freellm-api" || p == "freellmapi" || p == "free-llm-api")
      return "freellmapi";
   if (p == "openai" || p == "gpt")
      return "openai";
   if (p == "open-router" || p == "openrouter-ai")
      return "openrouter";
   if (p == "google" || p == "google-gemini" || p == "vertex")
      return "gemini";
   if (p == "grok")
      return "xai";
   if (p == "koboldcpp" || p == "kobold-cpp")
      return "kobold";
   if (p == "llama.cpp" || p == "llama-cpp" || p == "localai")
      return "llamacpp";
   if (p == "lm-studio")
      return "lmstudio";
   return p;
}

std::string provider_default_base(const std::string& provider)
{
   const std::string p = normalize_provider(provider);
   if (p == "local")
      return "http://127.0.0.1:11434"; // Ollama
   if (p == "freellmapi")
      return "http://127.0.0.1:3001/v1"; // local FreeLLMAPI router
   if (p == "fcc")
      return "http://127.0.0.1:8082/v1"; // local free-claude-code server
   if (p == "openai")
      return "https://api.openai.com/v1";
   if (p == "groq")
      return "https://api.groq.com/openai/v1";
   if (p == "openrouter")
      return "https://openrouter.ai/api/v1";
   if (p == "mistral")
      return "https://api.mistral.ai/v1";
   if (p == "deepseek")
      return "https://api.deepseek.com/v1";
   if (p == "together")
      return "https://api.together.xyz/v1";
   if (p == "cerebras")
      return "https://api.cerebras.ai/v1";
   if (p == "xai")
      return "https://api.x.ai/v1";
   if (p == "gemini")
      return "https://generativelanguage.googleapis.com/v1beta/openai";
   // Endpoints discovered on this machine are named "custom:<port>".
   if (p.rfind("custom:", 0) == 0)
      return "http://127.0.0.1:" + p.substr(7) + "/v1";
   if (p == "root" || p == "custom")
      return "";
   if (p == "lmstudio" || p == "llamacpp" || p == "vllm" || p == "textgen" || p == "kobold" || p == "jan"
      || p == "gpt4all" || p == "openwebui" || p == "sglang")
      return "http://127.0.0.1:1234/v1"; // best effort; the exact port is set by discovery
   // Unknown provider: no guess, the user must set the base URL.
   return "";
}

std::vector<std::string> known_providers()
{
   return {
      // Local servers
      "local", "fcc", "freellmapi", "lmstudio", "llamacpp", "vllm", "kobold", "jan", "gpt4all",
      "openwebui", "sglang",
      // Hosted, OpenAI-compatible
      "openai", "groq", "openrouter", "mistral", "deepseek", "together", "cerebras", "xai", "gemini"
   };
}

std::vector<ProviderProfile> Config::default_profiles()
{
   ProviderProfile local;
   local.name = "local";
   local.provider = "local";
   local.model = "llama3.1:latest";

   ProviderProfile freellmapi;
   freellmapi.name = "freellmapi";
   freellmapi.provider = "freellmapi";
   freellmapi.api_base_url = provider_default_base("freellmapi");
   freellmapi.model = "auto";

   ProviderProfile fcc;
   fcc.name = "fcc";
   fcc.provider = "fcc";
   fcc.api_base_url = provider_default_base("fcc");
   fcc.model = "claude-haiku-5-5";

   ProviderProfile openai;
   openai.name = "openai";
   openai.provider = "openai";
   openai.model = "gpt-4o-mini";

   return { local, freellmapi, fcc, openai };
}

const ProviderProfile* Config::profile(const std::string& name) const
{
   for (const ProviderProfile& p : profiles)
      if (p.name == name)
         return &p;
   return nullptr;
}

bool Config::use_profile(const std::string& name)
{
   const ProviderProfile* p = profile(name);
   if (!p)
      return false;
   active_profile = p->name;
   api_provider = normalize_provider(p->provider.empty() ? p->name : p->provider);
   api_base_url = p->api_base_url;
   api_key = p->api_key;
   if (!p->model.empty())
      model = p->model;
   return true;
}

void Config::sync_active_profile()
{
   api_provider = normalize_provider(api_provider);
   if (active_profile.empty())
      active_profile = api_provider;

   ProviderProfile* target = nullptr;
   for (ProviderProfile& p : profiles) {
      if (p.name == active_profile) {
         target = &p;
         break;
      }
   }
   if (!target) {
      // Renamed by hand in the Provider field: reuse a profile with that
      // provider, otherwise adopt the provider name as the profile name.
      for (ProviderProfile& p : profiles) {
         if (normalize_provider(p.name) == api_provider || normalize_provider(p.provider) == api_provider) {
            target = &p;
            break;
         }
      }
      if (target) {
         active_profile = target->name;
      } else {
         ProviderProfile created;
         created.name = active_profile;
         profiles.push_back(created);
         target = &profiles.back();
      }
   }
   target->provider = api_provider;
   target->api_base_url = api_base_url;
   target->api_key = api_key;
   target->model = model;
   if (target->name.empty())
      target->name = api_provider;
}

Config Config::load(const std::string& config_path)
{
   Config cfg;
   std::ifstream in(config_path);
   const bool opened = static_cast<bool>(in);
   if (opened) try {
      nlohmann::json j;
      in >> j;
      if (j.contains("api_provider")) cfg.api_provider = j["api_provider"].get<std::string>();
      if (j.contains("api_key")) cfg.api_key = j["api_key"].get<std::string>();
      if (j.contains("api_base_url")) cfg.api_base_url = j["api_base_url"].get<std::string>();
      if (j.contains("model")) cfg.model = j["model"].get<std::string>();
      if (j.contains("max_tokens")) cfg.max_tokens = j["max_tokens"].get<int>();
      if (j.contains("temperature")) cfg.temperature = j["temperature"].get<double>();
      if (j.contains("timeout_seconds")) cfg.timeout_seconds = j["timeout_seconds"].get<int>();
      if (j.contains("active_profile")) cfg.active_profile = j["active_profile"].get<std::string>();
      if (j.contains("discover_local")) cfg.discover_local = j["discover_local"].get<bool>();

      if (j.contains("profiles") && j["profiles"].is_array()) {
         for (const auto& jp : j["profiles"]) {
            if (!jp.is_object())
               continue;
            ProviderProfile p;
            if (jp.contains("name")) p.name = jp["name"].get<std::string>();
            if (jp.contains("provider")) p.provider = jp["provider"].get<std::string>();
            if (jp.contains("api_base_url")) p.api_base_url = jp["api_base_url"].get<std::string>();
            if (jp.contains("api_key")) p.api_key = jp["api_key"].get<std::string>();
            if (jp.contains("model")) p.model = jp["model"].get<std::string>();
            if (p.name.empty())
               p.name = p.provider.empty() ? "profil" : p.provider;
            cfg.profiles.push_back(p);
         }
      }
   } catch (...) {
      cfg.profiles.clear();
   }

   if (cfg.profiles.empty()) {
      // First run or pre-profile file: seed the built-in presets and fold the
      // flat fields into the matching one so no setting is lost.
      cfg.profiles = Config::default_profiles();
      const std::string name = normalize_provider(cfg.api_provider);
      bool found = false;
      for (ProviderProfile& p : cfg.profiles) {
         if (normalize_provider(p.provider) == name) {
            p.name = name;
            p.provider = name;
            p.api_base_url = cfg.api_base_url;
            p.api_key = cfg.api_key;
            p.model = cfg.model;
            cfg.active_profile = name;
            found = true;
            break;
         }
      }
      if (!found) {
         ProviderProfile p;
         p.name = name;
         p.provider = name;
         p.api_base_url = cfg.api_base_url;
         p.api_key = cfg.api_key;
         p.model = cfg.model;
         cfg.profiles.push_back(p);
         cfg.active_profile = name;
      }
   }

   if (cfg.active_profile.empty() || !cfg.use_profile(cfg.active_profile))
      cfg.use_profile(cfg.profiles.front().name);
   cfg.api_provider = normalize_provider(cfg.api_provider);
   return cfg;
}

bool Config::save(const std::string& config_path) const
{
   try {
      namespace fs = std::filesystem;
      fs::create_directories(fs::path(config_path).parent_path());
      Config copy = *this;
      copy.sync_active_profile();

      nlohmann::json list = nlohmann::json::array();
      for (const ProviderProfile& p : copy.profiles) {
         list.push_back({ { "name", p.name },
            { "provider", normalize_provider(p.provider.empty() ? p.name : p.provider) },
            { "api_base_url", p.api_base_url }, { "api_key", p.api_key }, { "model", p.model } });
      }
      nlohmann::json j = {
         { "active_profile", copy.active_profile },
         { "profiles", list },
         { "discover_local", discover_local },
         // Flat fields mirror the active profile: older builds and the CLI read them.
         { "api_provider", copy.api_provider },
         { "api_key", copy.api_key },
         { "api_base_url", copy.api_base_url },
         { "model", copy.model },
         { "max_tokens", max_tokens },
         { "temperature", temperature },
         { "timeout_seconds", timeout_seconds }
      };
      const fs::path target(config_path);
      const fs::path tmppath = fs::path(config_path + ".tmp");
      {
         std::ofstream out(tmppath);
         out << j.dump(2) << '\n';
         if (!out)
            return false;
      }
      fs::permissions(tmppath, fs::perms::owner_read | fs::perms::owner_write,
         fs::perm_options::replace);
      fs::rename(tmppath, target);
      return true;
   } catch (...) {
      return false;
   }
}

std::string Config::default_config_path()
{
   const char* home = getenv("HOME");
   if (!home || !*home)
      return "iaassistant.conf";
   return std::string(home) + "/.config/vpinball/iaassistant.conf";
}

std::vector<std::string> list_models(const Config& config)
{
   std::vector<std::string> names;
   for (const ModelSource& src : discover_models(config))
      names.push_back(src.model);
   return names;
}

std::unique_ptr<IClientAI> create_client(const Config& config)
{
   const std::string p = normalize_provider(config.api_provider);
   return std::make_unique<OpenAICompatClient>(config, p == "local" ? "local" : p,
      provider_default_base(p));
}

} // namespace iaassistant
