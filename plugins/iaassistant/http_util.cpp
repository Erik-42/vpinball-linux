// license:GPLv3+
// Minimal HTTP helpers shared by the AI clients and the local endpoint scanner.

#include "http_util.h"

#include "common.h"

#include <array>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <sys/wait.h>
#include <unistd.h>

namespace iaassistant {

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

HttpResult http_get(const std::string& url, int timeout_seconds, const std::string& api_key = {})
{
   namespace fs = std::filesystem;
   HttpResult out;
   const fs::path errf = fs::temp_directory_path() / ("iaassistant-get-" + std::to_string(getpid()) + ".err");
   std::ostringstream cmd;
   cmd << "curl -sS --max-time " << timeout_seconds;
   if (!api_key.empty())
      cmd << " -H " << shell_quote("Authorization: Bearer " + api_key);
   cmd << ' ' << shell_quote(url)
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

} // namespace iaassistant
