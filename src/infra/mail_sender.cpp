// mail_sender.cpp - console, SMTP and Brevo sending through the curl command-line tool.
#include "mail_sender.h"
#include "security.h"
#include "json.h"
#include "utils.h"
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>

static std::string env(const char* name) {
    const char* v = std::getenv(name);
    return v ? std::string(v) : std::string();
}

std::string missingMailSettings(const std::string& mode) {
    std::string missing;
    if (mode == "smtp") {
        const char* names[5] = {"VELORA_SMTP_HOST", "VELORA_SMTP_PORT", "VELORA_SMTP_USER", "VELORA_SMTP_PASS", "VELORA_MAIL_FROM"};
        for (int i = 0; i < 5; i++) if (env(names[i]).empty()) missing += std::string(missing.empty() ? "" : ", ") + names[i];
    } else if (mode == "brevo_api") {
        const char* names[2] = {"VELORA_BREVO_API_KEY", "VELORA_MAIL_FROM"};
        for (int i = 0; i < 2; i++) if (env(names[i]).empty()) missing += std::string(missing.empty() ? "" : ", ") + names[i];
    }
    return missing;
}

// Removes CR/LF so a value can never add a mail header.
static std::string oneLine(const std::string& s) {
    std::string out;
    for (size_t i = 0; i < s.size(); i++) if (s[i] != '\r' && s[i] != '\n') out += s[i];
    return out;
}

// Writes a private temporary file and returns its path ("" on failure).
static std::string writeTemp(const std::string& content) {
    std::error_code ec;
    std::string path = (std::filesystem::temp_directory_path(ec) / ("velora_" + randomHex(16) + ".tmp")).string();
    std::ofstream out(path.c_str(), std::ios::binary);
    if (!out) return "";
    out << content;
    out.close();
#ifndef _WIN32
    std::filesystem::permissions(path, std::filesystem::perms::owner_read | std::filesystem::perms::owner_write, ec);
#endif
    return path;
}

// Runs curl with a --config file (so passwords never appear in a command line).
static bool runCurl(const std::string& configPath) {
#ifdef _WIN32
    std::string cmd = "\"\"curl.exe\" --silent --show-error --fail --config \"" + configPath + "\" >NUL 2>&1\"";
#else
    std::string cmd = "curl --silent --show-error --fail --config '" + configPath + "' >/dev/null 2>&1";
#endif
    return std::system(cmd.c_str()) == 0;
}

static std::string cfgQuote(const std::string& s) {
    std::string out = "\"";
    for (size_t i = 0; i < s.size(); i++) { if (s[i] == '"' || s[i] == '\\') out += '\\'; out += s[i]; }
    return out + "\"";
}

// "Velora <me@x.com>" -> "me@x.com" (the SMTP envelope needs the bare address).
static std::string bareAddress(const std::string& s) {
    size_t a = s.find('<'), b = s.find('>');
    return (a != std::string::npos && b != std::string::npos && b > a) ? s.substr(a + 1, b - a - 1) : s;
}

static bool sendSmtp(const MailJob& job) {
    std::string from = oneLine(env("VELORA_MAIL_FROM")), to = oneLine(job.to);
    std::string message = "From: " + from + "\r\nTo: " + to + "\r\nSubject: " + oneLine(job.subject) +
                          "\r\nMIME-Version: 1.0\r\nContent-Type: text/plain; charset=UTF-8\r\n\r\n" + job.body + "\r\n";
    std::string msgPath = writeTemp(message);
    // Port 465 = implicit TLS (smtps://); anything else (587) = STARTTLS, which curl requires with ssl-reqd.
    std::string scheme = env("VELORA_SMTP_PORT") == "465" ? "smtps://" : "smtp://";
    std::string cfg = "url = " + cfgQuote(scheme + env("VELORA_SMTP_HOST") + ":" + env("VELORA_SMTP_PORT")) + "\n" +
                      "ssl-reqd\nmax-time = 20\nuser = " + cfgQuote(env("VELORA_SMTP_USER") + ":" + env("VELORA_SMTP_PASS")) + "\n" +
                      "mail-from = " + cfgQuote(bareAddress(from)) + "\nmail-rcpt = " + cfgQuote(bareAddress(to)) + "\nupload-file = " + cfgQuote(msgPath) + "\n";
    std::string cfgPath = writeTemp(cfg);
    bool ok = !msgPath.empty() && !cfgPath.empty() && runCurl(cfgPath);
    if (!ok) ok = !msgPath.empty() && !cfgPath.empty() && runCurl(cfgPath);   // one retry
    std::remove(msgPath.c_str()); std::remove(cfgPath.c_str());
    return ok;
}

static bool sendBrevo(const MailJob& job) {
    JsonWriter w;
    w.beginObject();
    w.key("sender"); w.beginObject(); w.kv("email", oneLine(env("VELORA_MAIL_FROM"))); w.kv("name", "Velora"); w.endObject();
    w.key("to"); w.beginArray(); w.beginObject(); w.kv("email", oneLine(job.to)); w.endObject(); w.endArray();
    w.kv("subject", oneLine(job.subject)); w.kv("textContent", job.body);
    w.endObject();
    std::string bodyPath = writeTemp(w.text());
    std::string cfg = "url = \"https://api.brevo.com/v3/smtp/email\"\nrequest = \"POST\"\nmax-time = 15\n"
                      "header = " + cfgQuote("api-key: " + env("VELORA_BREVO_API_KEY")) + "\nheader = \"Content-Type: application/json\"\n"
                      "data = " + cfgQuote("@" + bodyPath) + "\n";
    std::string cfgPath = writeTemp(cfg);
    bool ok = !bodyPath.empty() && !cfgPath.empty() && runCurl(cfgPath);
    if (!ok) ok = !bodyPath.empty() && !cfgPath.empty() && runCurl(cfgPath);
    std::remove(bodyPath.c_str()); std::remove(cfgPath.c_str());
    return ok;
}

bool sendMail(const std::string& mode, const MailJob& job, std::string& errorOut) {
    errorOut.clear();
    if (mode == "console") {
        std::printf("\n===== SIMULATED EMAIL =====\nTo: %s\nSubject: %s\n\n%s\n===========================\n", job.to.c_str(), job.subject.c_str(), job.body.c_str());
        std::fflush(stdout);
        return true;
    }
    std::string missing = missingMailSettings(mode);
    if (!missing.empty()) { errorOut = "missing environment variables: " + missing; return false; }
    bool ok = mode == "brevo_api" ? sendBrevo(job) : sendSmtp(job);
    if (!ok) errorOut = "curl could not send the message (check host, port, account and that curl.exe exists)";
    return ok;
}
