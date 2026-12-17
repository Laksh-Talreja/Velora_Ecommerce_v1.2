// secrets.cpp - see secrets.h.
#include "secrets.h"
#include <cstdlib>
#include <fstream>

static std::string strip(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r')) a++;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r')) b--;
    return s.substr(a, b - a);
}

int loadSecretsFile(const std::string& path) {
    std::ifstream in(path.c_str());
    if (!in) return 0;
    std::string line; int applied = 0;
    while (std::getline(in, line)) {
        line = strip(line);
        if (line.empty() || line[0] == '#') continue;
        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string key = strip(line.substr(0, eq)), val = strip(line.substr(eq + 1));
        if (val.size() >= 2 && val[0] == '"' && val[val.size() - 1] == '"') val = val.substr(1, val.size() - 2);
        if (key.compare(0, 7, "VELORA_") != 0 || val.empty()) continue;
        const char* cur = std::getenv(key.c_str());
        if (cur && *cur) continue;
#ifdef _WIN32
        _putenv_s(key.c_str(), val.c_str());
#else
        setenv(key.c_str(), val.c_str(), 1);
#endif
        applied++;
    }
    return applied;
}
