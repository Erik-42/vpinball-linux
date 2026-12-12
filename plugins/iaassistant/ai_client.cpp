// license:GPLv3+
// IA Assistant — AI HTTP clients (Linux: curl CLI, no libcurl-dev required)

#include "common.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <sys/wait.h>
#include <unistd.h>

namespace iaassistant {
namespace {

std::string shell_quote(const std::string& s)
{
   std::string out = "'";
   for (char c : s) {
      if (c == '\'')
         out += "'\\''";
      else
         out += c;
   }
   out += '\'';
   return out;
}

struct HttpResult {
   std::string body;
   std::string error;
   int curl_exit = 0;
};

HttpResult http_get(const std::string& url, int timeout_seconds)
{
   namespace fs = std::filesystem;
   HttpResult out;
   const fs::path errf = fs::temp_directory_path() / ("iaassistant-get-" + std::to_string(getpid()) + ".err");
   std::ostringstream cmd;
   cmd << "curl -sS --max-time " << timeout_seconds
       << ' ' << shell_quote(url)
       << " 2>" << shell_quote(errf.string());

   FILE* pipe = popen(cmd.str().c_str(), "r");
   if (!pipe) {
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
   fs::remove(errf);

   if (out.body.empty()) {
      if (!err.empty())
         out.error = err;
      else if (out.curl_exit == 28)
         out.error = "curl timeout talking to AI service";
      else if (out.curl_exit != 0)
         out.error = "curl exit " + std::to_string(out.curl_exit);
      else
         out.error = ERR_CONNECTION_FAILED;
   }
   return out;
}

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
      prompt << "- " << elem.name << " type=" << static_cast<int>(elem.type)
             << " at (" << elem.x << ", " << elem.y << ")\n";
      if (++n >= max_items)
         return prompt.str();
   }
   for (const auto& elem : analysis.elements) {
      if (interesting(elem.type))
         continue;
      prompt << "- " << elem.name << " type=" << static_cast<int>(elem.type) << "\n";
      if (++n >= max_items)
         break;
   }
   return prompt.str();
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
      if (name_ == "local")
         return true;
      return !config_.api_key.empty() || name_ == "freellmapi";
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

      const int timeout = config_.timeout_seconds > 0 ? config_.timeout_seconds : 180;
      const int predict = (name_ == "local")
         ? std::min(std::max(config_.max_tokens, 32), 80)
         : config_.max_tokens;
      const std::string model = config_.model.empty() ? "llama3.1:latest" : config_.model;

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
                  { "num_ctx", 1024 }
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
      return parse_ai_response(http);
   }

   AIResult analyze_table(const TableAnalysis& analysis) override
   {
      std::ostringstream prompt;
      prompt << "Assistant flipper VPX. Reponds en francais, max 5 puces courtes.\n"
             << "Fichier: " << analysis.filename << "\n"
             << summarize_elements(analysis, 12);
      return call(prompt.str());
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
      std::ostringstream prompt;
      prompt << "Tu es un expert Visual Pinball. Donne exactement 5 conseils concrets "
             << "pour ameliorer le gameplay/layout (pas de questions). Francais, puces courtes.\n"
             << summarize_elements(analysis, 12);
      return call(prompt.str());
   }
};

} // namespace

Config Config::load(const std::string& config_path)
{
   Config cfg;
   std::ifstream in(config_path);
   if (!in)
      return cfg;
   try {
      nlohmann::json j;
      in >> j;
      if (j.contains("api_provider")) cfg.api_provider = j["api_provider"].get<std::string>();
      if (j.contains("api_key")) cfg.api_key = j["api_key"].get<std::string>();
      if (j.contains("api_base_url")) cfg.api_base_url = j["api_base_url"].get<std::string>();
      if (j.contains("model")) cfg.model = j["model"].get<std::string>();
      if (j.contains("max_tokens")) cfg.max_tokens = j["max_tokens"].get<int>();
      if (j.contains("temperature")) cfg.temperature = j["temperature"].get<double>();
      if (j.contains("timeout_seconds")) cfg.timeout_seconds = j["timeout_seconds"].get<int>();
   } catch (...) {
   }
   return cfg;
}

bool Config::save(const std::string& config_path) const
{
   try {
      namespace fs = std::filesystem;
      fs::create_directories(fs::path(config_path).parent_path());
      nlohmann::json j = {
         { "api_provider", api_provider },
         { "api_key", api_key },
         { "api_base_url", api_base_url },
         { "model", model },
         { "max_tokens", max_tokens },
         { "temperature", temperature },
         { "timeout_seconds", timeout_seconds }
      };
      std::ofstream out(config_path);
      out << j.dump(2);
      return static_cast<bool>(out);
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

std::unique_ptr<IClientAI> create_client(const Config& config)
{
   const std::string& p = config.api_provider;
   if (p == "fcc")
      return std::make_unique<OpenAICompatClient>(config, "fcc", "https://api.fcc.dev/v1");
   if (p == "openai")
      return std::make_unique<OpenAICompatClient>(config, "openai", "https://api.openai.com/v1");
   if (p == "freellmapi" || p == "ollama")
      return std::make_unique<OpenAICompatClient>(config, "freellmapi", "https://api.freellmapi.com/v1");
   return std::make_unique<OpenAICompatClient>(config, "local", "http://127.0.0.1:11434");
}

} // namespace iaassistant
