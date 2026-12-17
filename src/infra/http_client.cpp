// http_client.cpp - see http_client.h.
#include "http_client.h"
#include "security.h"
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

static std::string tempFile(const std::string& tag) {
    std::error_code ec;
    return (std::filesystem::temp_directory_path(ec) / ("velora_" + tag + "_" + randomHex(16) + ".tmp")).string();
}

static bool writeFile(const std::string& path, const std::string& content) {
    std::ofstream out(path.c_str(), std::ios::binary);
    if (!out) return false;
    out << content; out.close();
#ifndef _WIN32
    std::error_code ec;
    std::filesystem::permissions(path, std::filesystem::perms::owner_read | std::filesystem::perms::owner_write, ec);
#endif
    return true;
}

static std::string readFile(const std::string& path) {
    std::ifstream in(path.c_str(), std::ios::binary);
    std::stringstream ss; ss << in.rdbuf();
    return ss.str();
}

static std::string q(const std::string& s) {
    std::string out = "\"";
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '"' || s[i] == '\\') out += '\\';
        if (s[i] == '\r' || s[i] == '\n') continue;
        out += s[i];
    }
    return out + "\"";
}

HttpClientResult httpRequest(const std::string& method, const std::string& url, const std::vector<std::string>& headers,
                             const std::string& body, int timeoutSeconds) {
    HttpClientResult r; r.ok = false; r.status = 0;
    std::string cfgPath = tempFile("cfg"), bodyPath = tempFile("req"), outPath = tempFile("out"), codePath = tempFile("code");
    std::string cfg = "url = " + q(url) + "\nsilent\nshow-error\nmax-time = " + std::to_string(timeoutSeconds) + "\n" +
                      "output = " + q(outPath) + "\nwrite-out = \"%{http_code}\"\n";
    if (method == "POST") {
        if (!writeFile(bodyPath, body)) { r.error = "temp file failed"; return r; }
        cfg += "request = \"POST\"\ndata-binary = " + q("@" + bodyPath) + "\n";
    }
    for (size_t i = 0; i < headers.size(); i++) cfg += "header = " + q(headers[i]) + "\n";
    if (!writeFile(cfgPath, cfg)) { r.error = "temp file failed"; return r; }
#ifdef _WIN32
    std::string cmd = "\"\"curl.exe\" --config \"" + cfgPath + "\" >\"" + codePath + "\" 2>NUL\"";
#else
    std::string cmd = "curl --config '" + cfgPath + "' >'" + codePath + "' 2>/dev/null";
#endif
    int rc = std::system(cmd.c_str());
    std::string code = readFile(codePath);
    r.body = readFile(outPath);
    std::remove(cfgPath.c_str()); std::remove(bodyPath.c_str()); std::remove(outPath.c_str()); std::remove(codePath.c_str());
    r.status = std::atoi(code.c_str());
    r.ok = rc == 0 && r.status > 0;
    if (!r.ok) r.error = "could not reach the payment provider";
    return r;
}
