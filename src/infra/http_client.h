// http_client.h - small outbound HTTPS client built on the curl command-line tool (same approach as the mail sender).
#ifndef VELORA_HTTP_CLIENT_H
#define VELORA_HTTP_CLIENT_H
#include <string>
#include <vector>

struct HttpClientResult { bool ok; int status; std::string body; std::string error; };

// method GET or POST. headers are "Name: value" lines. Secrets travel in a private temporary --config file, never on a command line.
HttpClientResult httpRequest(const std::string& method, const std::string& url, const std::vector<std::string>& headers,
                             const std::string& body, int timeoutSeconds);

#endif
