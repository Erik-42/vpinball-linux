// license:GPLv3+
// Minimal HTTP helpers shared by the AI clients and the local endpoint scanner.
// Uses the system curl binary so no libcurl-dev is required.

#pragma once

#include <string>

namespace iaassistant {

struct HttpResult {
   std::string body;
   std::string error;
   int curl_exit = 0;
};

std::string shell_quote(const std::string& s);

HttpResult http_get(const std::string& url, int timeout_seconds, const std::string& api_key = {});

} // namespace iaassistant
