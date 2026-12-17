// http_server.cpp - sockets, request parsing, routing, static files and security headers.
#include <algorithm>
#include "http_server.h"
#include "../app_context.h"
#include "json.h"
#include "utils.h"
#include <cstdio>
#include <cstring>
#include <ctime>
#include <fstream>
#include <sstream>
#include <thread>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET sock_t;
static void closeSock(sock_t s) { closesocket(s); }
static const sock_t BAD_SOCK = INVALID_SOCKET;
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
typedef int sock_t;
static void closeSock(sock_t s) { close(s); }
static const sock_t BAD_SOCK = -1;
#endif

static const size_t MAX_HEADER_BYTES = 16 * 1024;
static const size_t MAX_BODY_BYTES = 64 * 1024;
static const size_t MAX_UPLOAD_BYTES = 5 * 1024 * 1024 + 4096;   // only POST /api/admin/uploads, and only after admin auth

// ---------------- router ----------------
void Router::add(const std::string& method, const std::string& pattern, HandlerFn fn) {
    Route r; r.method = method; r.pattern = pattern; r.fn = fn;
    routes.push_back(r);
}

// Compares a path with one pattern. {name} segments capture a value (letters, digits, - and _ only).
static bool matchPattern(const std::string& pattern, const std::string& path, PathParams& params) {
    std::vector<std::string> a = split(pattern, '/'), b = split(path, '/');
    if (a.size() != b.size()) return false;
    PathParams found;
    for (size_t i = 0; i < a.size(); i++) {
        if (a[i].size() > 2 && a[i][0] == '{') {
            if (!isValidIdFormat(b[i])) return false;
            found[a[i].substr(1, a[i].size() - 2)] = b[i];
        } else if (a[i] != b[i]) return false;
    }
    params = found;
    return true;
}

int Router::find(const std::string& method, const std::string& path, HandlerFn& fn, PathParams& params) const {
    bool pathSeen = false;
    for (size_t i = 0; i < routes.size(); i++) {
        PathParams p;
        if (!matchPattern(routes[i].pattern, path, p)) continue;
        pathSeen = true;
        if (routes[i].method == method) { fn = routes[i].fn; params = p; return 0; }
    }
    return pathSeen ? 405 : 404;
}

// ---------------- JSON answers ----------------
void sendJsonOk(HttpResponse& rs, const std::string& dataJson, int status) {
    rs.status = status;
    rs.body = "{\"ok\":true,\"data\":" + dataJson + "}";
}

void sendJsonError(HttpResponse& rs, int status, const std::string& code, const std::string& message,
                   const std::string& field, const std::string& detailsJson) {
    rs.status = status;
    JsonWriter w;
    w.beginObject(); w.kvBool("ok", false);
    w.key("error"); w.beginObject();
    w.kv("code", code); w.kv("message", message);
    if (field.empty()) w.kvNull("field"); else w.kv("field", field);
    w.key("details");
    if (detailsJson.empty()) w.nullValue(); else w.raw(detailsJson);
    w.endObject(); w.endObject();
    rs.body = w.text();
}

// ---------------- low-level socket helpers ----------------
static const char* statusText(int s) {
    switch (s) {
        case 200: return "OK"; case 201: return "Created"; case 204: return "No Content"; case 302: return "Found"; case 303: return "See Other"; case 400: return "Bad Request";
        case 401: return "Unauthorized"; case 403: return "Forbidden"; case 404: return "Not Found"; case 405: return "Method Not Allowed";
        case 409: return "Conflict"; case 413: return "Payload Too Large"; case 422: return "Unprocessable Entity";
        case 429: return "Too Many Requests"; case 431: return "Request Header Fields Too Large"; case 502: return "Bad Gateway";
        case 503: return "Service Unavailable"; default: return "Internal Server Error";
    }
}

static bool sendAll(sock_t s, const std::string& data) {
    size_t sent = 0;
    while (sent < data.size()) {
#ifdef _WIN32
        int n = send(s, data.data() + sent, (int)(data.size() - sent), 0);
#else
        ssize_t n = send(s, data.data() + sent, data.size() - sent, MSG_NOSIGNAL);
#endif
        if (n <= 0) return false;
        sent += (size_t)n;
    }
    return true;
}

static void setTimeouts(sock_t s, int seconds) {
#ifdef _WIN32
    DWORD ms = (DWORD)seconds * 1000;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char*)&ms, sizeof ms);
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (const char*)&ms, sizeof ms);
#else
    struct timeval tv; tv.tv_sec = seconds; tv.tv_usec = 0;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
#endif
}

// Adds the headers every response carries.
static void addCommonHeaders(HttpResponse& rs, bool isApi) {
    rs.headers.push_back(std::make_pair("X-Content-Type-Options", "nosniff"));
    rs.headers.push_back(std::make_pair("X-Frame-Options", "DENY"));
    rs.headers.push_back(std::make_pair("Referrer-Policy", "same-origin"));
    bool hasCsp = false;                                   // a handler may set its own (the payment redirect page does)
    for (size_t i = 0; i < rs.headers.size(); i++) if (rs.headers[i].first == "Content-Security-Policy") hasCsp = true;
    if (!hasCsp) rs.headers.push_back(std::make_pair("Content-Security-Policy",
        "default-src 'self'; script-src 'self'; style-src 'self' 'unsafe-inline' https://fonts.googleapis.com; "
        "font-src 'self' https://fonts.gstatic.com; img-src 'self' data:; connect-src 'self'; "
        "frame-ancestors 'none'; base-uri 'self'; form-action 'self'"));
    if (isApi) rs.headers.push_back(std::make_pair("Cache-Control", "no-store"));
}

static std::string buildResponse(const HttpResponse& rs, bool headOnly) {
    std::string out = "HTTP/1.1 " + std::to_string(rs.status) + " " + statusText(rs.status) + "\r\n";
    if (rs.status != 204) out += "Content-Type: " + rs.contentType + "\r\n";
    out += "Content-Length: " + std::to_string(rs.status == 204 ? 0 : rs.body.size()) + "\r\nConnection: close\r\n";
    for (size_t i = 0; i < rs.headers.size(); i++) out += rs.headers[i].first + ": " + rs.headers[i].second + "\r\n";
    out += "\r\n";
    if (!headOnly && rs.status != 204) out += rs.body;
    return out;
}

// After an early answer, read and throw away a bounded amount of the unread body (never stored) so the client can read our answer
// instead of seeing a connection reset.
static void drainAndClose(sock_t s, size_t alreadyRead, size_t contentLength) {
#ifdef _WIN32
    shutdown(s, SD_SEND);
#else
    shutdown(s, SHUT_WR);
#endif
    char junk[16384];
    size_t total = alreadyRead, limit = std::min(contentLength, (size_t)8 * 1024 * 1024);
    time_t deadline = time(0) + 6;
    while (total < limit && time(0) <= deadline) {
        int n = (int)recv(s, junk, sizeof junk, 0);
        if (n <= 0) break;
        total += (size_t)n;
    }
    closeSock(s);
}

static void sendRawError(sock_t s, int status, const std::string& code, const std::string& message) {
    HttpResponse rs;
    sendJsonError(rs, status, code, message);
    addCommonHeaders(rs, true);
    sendAll(s, buildResponse(rs, false));
}

// ---------------- request parsing ----------------
// Reads until the blank line after the headers. Returns 0 ok, otherwise an HTTP status to answer with.
static int readHead(sock_t s, std::string& buffer, size_t& headEnd) {
    char chunk[4096];
    time_t deadline = time(0) + 10;
    while (true) {
        size_t pos = buffer.find("\r\n\r\n");
        if (pos != std::string::npos) { headEnd = pos + 4; return headEnd > MAX_HEADER_BYTES ? 431 : 0; }
        if (buffer.size() > MAX_HEADER_BYTES) return 431;
        if (time(0) > deadline) return 400;
        int n = (int)recv(s, chunk, sizeof chunk, 0);
        if (n <= 0) return 400;
        buffer.append(chunk, (size_t)n);
    }
}

static void parseQuery(const std::string& raw, std::map<std::string, std::string>& out) {
    std::vector<std::string> parts = split(raw, '&');
    for (size_t i = 0; i < parts.size(); i++) {
        if (parts[i].empty()) continue;
        size_t eq = parts[i].find('=');
        std::string k = urlDecode(parts[i].substr(0, eq)), v = eq == std::string::npos ? "" : urlDecode(parts[i].substr(eq + 1));
        for (size_t j = 0; j < v.size(); j++) if (v[j] == '+') v[j] = ' ';
        if (out.find(k) == out.end()) out[k] = v;
    }
}

// Parses the request line and headers. Returns 0 or an HTTP status.
static int parseHead(const std::string& head, HttpRequest& rq, size_t& contentLength) {
    std::vector<std::string> lines = split(head, '\n');
    if (lines.empty()) return 400;
    std::vector<std::string> first = split(trim(lines[0]), ' ');
    if (first.size() != 3 || first[2].compare(0, 5, "HTTP/") != 0 || first[1].empty() || first[1][0] != '/') return 400;
    rq.method = first[0];
    size_t q = first[1].find('?');
    rq.path = first[1].substr(0, q);
    if (q != std::string::npos) parseQuery(first[1].substr(q + 1), rq.query);
    contentLength = 0;
    bool haveLength = false;
    for (size_t i = 1; i < lines.size(); i++) {
        std::string line = trim(lines[i]);
        if (line.empty()) continue;
        size_t colon = line.find(':');
        if (colon == std::string::npos || colon == 0) return 400;
        std::string name = toLower(trim(line.substr(0, colon))), value = trim(line.substr(colon + 1));
        if (name == "content-length") {
            long long n;
            if (haveLength || !parseIntSafe(value, n) || n < 0) return 400;        // duplicate or bad length
            haveLength = true; contentLength = (size_t)n;
        }
        if (rq.headers.find(name) == rq.headers.end()) rq.headers[name] = value;
    }
    if (rq.headers.count("transfer-encoding")) return 400;                        // chunked bodies are not supported
    rq.tunnel = rq.headers.count("cf-connecting-ip") || rq.headers.count("x-forwarded-for") ||
                rq.headers.count("x-forwarded-host") || rq.headers.count("forwarded");
    return 0;
}

// ---------------- static files ----------------
std::string mimeFor(const std::string& path) {
    size_t dot = path.rfind('.');
    std::string e = dot == std::string::npos ? "" : toLower(path.substr(dot + 1));
    if (e == "html") return "text/html; charset=utf-8";
    if (e == "css") return "text/css; charset=utf-8";
    if (e == "js" || e == "mjs") return "text/javascript; charset=utf-8";
    if (e == "json") return "application/json; charset=utf-8";
    if (e == "svg") return "image/svg+xml";
    if (e == "png") return "image/png";
    if (e == "jpg" || e == "jpeg") return "image/jpeg";
    if (e == "webp") return "image/webp";
    if (e == "ico") return "image/x-icon";
    if (e == "woff2") return "font/woff2";
    if (e == "txt") return "text/plain; charset=utf-8";
    return "application/octet-stream";
}

static void notFoundPage(HttpResponse& rs, int status, const std::string& text) {
    rs.status = status;
    rs.contentType = "text/html; charset=utf-8";
    rs.body = "<!doctype html><meta charset=utf-8><title>Velora</title><p style=\"font-family:sans-serif;padding:2rem\">" + text + "</p>";
}

// Serves one file from the frontend folder. A path with .. or a backslash is a plain 404.
static void serveStatic(AppContext& app, const HttpRequest& rq, HttpResponse& rs) {
    if (rq.method != "GET" && rq.method != "HEAD") { notFoundPage(rs, 405, "Method not allowed."); return; }
    std::string path = urlDecode(rq.path);
    if (path.find("..") != std::string::npos || path.find('\\') != std::string::npos || path.find('\0') != std::string::npos ||
        path.find(':') != std::string::npos) { notFoundPage(rs, 404, "Page not found."); return; }
    if (path.empty() || path[path.size() - 1] == '/') path += "index.html";
    std::ifstream in((app.frontendDir + path).c_str(), std::ios::binary);
    std::stringstream ss;
    if (!in) { notFoundPage(rs, 404, "Page not found."); return; }
    ss << in.rdbuf();
    if (ss.str().size() > 16u * 1024u * 1024u) { notFoundPage(rs, 404, "Page not found."); return; }
    rs.status = 200;
    rs.contentType = mimeFor(path);
    rs.body = ss.str();
    bool html = rs.contentType.compare(0, 9, "text/html") == 0;
    rs.headers.push_back(std::make_pair("Cache-Control", html ? "no-cache" : "max-age=3600"));
}

// ---------------- request handling ----------------
static std::string clientAddress(AppContext& app, const HttpRequest& rq) {
    if (!app.cfg.publicDemoMode || !rq.tunnel) return rq.clientIp;
    std::map<std::string, std::string>::const_iterator it = rq.headers.find("cf-connecting-ip");
    if (it == rq.headers.end()) it = rq.headers.find("x-forwarded-for");
    if (it == rq.headers.end()) return rq.clientIp;
    std::string ip = trim(it->second.substr(0, it->second.find(',')));
    if (ip.empty() || ip.size() > 45) return rq.clientIp;
    return ip;
}

static void addCors(AppContext& app, const HttpRequest& rq, HttpResponse& rs) {
    std::map<std::string, std::string>::const_iterator o = rq.headers.find("origin");
    if (app.cfg.allowedOrigin.empty() || o == rq.headers.end() || o->second != app.cfg.allowedOrigin) return;
    rs.headers.push_back(std::make_pair("Access-Control-Allow-Origin", app.cfg.allowedOrigin));
    rs.headers.push_back(std::make_pair("Vary", "Origin"));
    rs.headers.push_back(std::make_pair("Access-Control-Allow-Methods", "GET, POST, PUT, DELETE, OPTIONS"));
    rs.headers.push_back(std::make_pair("Access-Control-Allow-Headers", "Content-Type, Authorization, X-Session-Id"));
}

void HttpServer::handleApi(HttpRequest& rq, HttpResponse& rs) {
    std::string apiPath = rq.path.substr(4);
    if (apiPath.empty()) apiPath = "/";
    if (rq.method == "OPTIONS" && !app.cfg.allowedOrigin.empty()) { rs.status = 204; addCors(app, rq, rs); return; }
    addCors(app, rq, rs);
    bool admin = startsWith(apiPath, "/admin");
    int retry = 0;
    if (!app.limiter.consume("api:" + rq.clientIp, admin ? 600 : 300, 60, nowEpoch(), retry)) {
        rs.headers.push_back(std::make_pair("Retry-After", std::to_string(retry)));
        sendJsonError(rs, 429, "RATE_LIMITED", "Too many requests. Please slow down.", "", "{\"retryAfterSeconds\":" + std::to_string(retry) + "}");
        return;
    }
    HandlerFn fn = 0; PathParams params;
    int found = router.find(rq.method, apiPath, fn, params);
    if (found == 404) { sendJsonError(rs, 404, "NOT_FOUND", "We couldn't find what you were looking for."); return; }
    if (found == 405) { sendJsonError(rs, 405, "METHOD_NOT_ALLOWED", "This method is not allowed here."); return; }
    if (admin && app.cfg.publicDemoMode && rq.tunnel) {
        sendJsonError(rs, 403, "ADMIN_DISABLED_PUBLIC", "The admin area is disabled on the public demo link.");
        return;
    }
    fn(app, rq, params, rs);
}

void HttpServer::handleRequest(HttpRequest& rq, HttpResponse& rs) {
    rq.clientIp = clientAddress(app, rq);
    bool isApi = rq.path == "/api" || startsWith(rq.path, "/api/");
    if (isApi) { handleApi(rq, rs); return; }
    if (app.cfg.publicDemoMode && rq.tunnel && (rq.path == "/admin" || startsWith(rq.path, "/admin/"))) {
        notFoundPage(rs, 403, "Admin is disabled on the public demo link.");
        return;
    }
    serveStatic(app, rq, rs);
}

// Runs one request: parse, lock, handle, unlock, send mail, answer.
void HttpServer::serveConnection(long long client, const std::string& ip) {
    sock_t s = (sock_t)client;
    setTimeouts(s, 10);
    std::string buffer; size_t headEnd = 0, contentLength = 0;
    int err = readHead(s, buffer, headEnd);
    app.apiLock = &apiLock;
    HttpRequest rq; rq.lock = &apiLock; rq.clientIp = ip;
    if (err == 0) err = parseHead(buffer.substr(0, headEnd), rq, contentLength);
    if (err != 0) { sendRawError(s, err, err == 431 ? "VALIDATION_ERROR" : "BAD_JSON", "The request could not be read."); closeSock(s); return; }
    bool bigUpload = rq.method == "POST" && rq.path == "/api/admin/uploads";
    if (contentLength > (bigUpload ? MAX_UPLOAD_BYTES : MAX_BODY_BYTES)) { sendRawError(s, 413, "PAYLOAD_TOO_LARGE", bigUpload ? "The image is larger than 5 MB." : "The request is too large."); drainAndClose(s, buffer.size() - headEnd, contentLength); return; }
    if (bigUpload && contentLength > MAX_BODY_BYTES && onBigBodyGate) {      // never read megabytes for an unauthenticated caller
        HttpResponse gate; rq.clientIp = clientAddress(app, rq);
        apiLock.lock(); bool pass = onBigBodyGate(app, rq, gate); apiLock.unlock();
        if (!pass) { addCommonHeaders(gate, true); sendAll(s, buildResponse(gate, false)); drainAndClose(s, buffer.size() - headEnd, contentLength); return; }
    }
    rq.body = buffer.substr(headEnd);
    char chunk[16384];
    time_t deadline = time(0) + (bigUpload ? 40 : 10);
    while (rq.body.size() < contentLength && time(0) <= deadline) {
        int n = (int)recv(s, chunk, sizeof chunk, 0);
        if (n <= 0) break;
        rq.body.append(chunk, (size_t)n);
    }
    if (rq.body.size() < contentLength) { sendRawError(s, 400, "BAD_JSON", "The request body was incomplete."); closeSock(s); return; }
    rq.body.resize(contentLength);
    HttpResponse rs;
    apiLock.lock();
    try { handleRequest(rq, rs); }
    catch (const std::exception& e) { std::printf("ERROR: %s\n", e.what()); sendJsonError(rs, 500, "SERVER_ERROR", "Something went wrong. Please try again."); }
    apiLock.unlock();
    for (size_t i = 0; i < rs.mail.size(); i++) {         // slow work happens without the lock
        std::string why;
        if (!sendMail(app.cfg.mailMode, rs.mail[i], why)) {
            std::printf("MAIL ERROR: %s\n", why.c_str());
            apiLock.lock();
            if (onMailFailed) onMailFailed(app, rs.mail[i], rs);
            apiLock.unlock();
        }
    }
    addCommonHeaders(rs, rq.path == "/api" || startsWith(rq.path, "/api/"));
    if (rs.status == 429 && !rs.headers.empty()) { /* Retry-After already added by the handler */ }
    sendAll(s, buildResponse(rs, rq.method == "HEAD"));
    closeSock(s);
}

void connectionThread(HttpServer* self, long long client, std::string ip) {
    self->serveConnection(client, ip);
    std::lock_guard<std::mutex> g(self->activeLock);
    self->active--;
}

// ---------------- listening ----------------
HttpServer::HttpServer(AppContext& a, Router& r) : onMailFailed(0), onTick(0), onBigBodyGate(0), app(a), router(r), listenSocket(-1), active(0) {}

bool HttpServer::start(std::string& errorOut) {
#ifdef _WIN32
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) { errorOut = "WSAStartup failed"; return false; }
#endif
    sock_t s = socket(AF_INET, SOCK_STREAM, 0);
    if (s == BAD_SOCK) { errorOut = "could not create a socket"; return false; }
    int yes = 1;
#ifndef _WIN32
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof yes);   // Windows would allow two servers on one port, so it is skipped there
#endif
    sockaddr_in addr;
    std::memset(&addr, 0, sizeof addr);
    addr.sin_family = AF_INET;
    addr.sin_port = htons((unsigned short)app.cfg.port);
    if (inet_pton(AF_INET, app.cfg.bindAddress.c_str(), &addr.sin_addr) != 1) { errorOut = "bad bind_address"; closeSock(s); return false; }
    if (bind(s, (sockaddr*)&addr, sizeof addr) != 0) { errorOut = "port " + std::to_string(app.cfg.port) + " is already in use (or not allowed)"; closeSock(s); return false; }
    if (listen(s, 64) != 0) { errorOut = "listen failed"; closeSock(s); return false; }
    listenSocket = (long long)s;
    return true;
}

void HttpServer::run() {
    sock_t ls = (sock_t)listenSocket;
    while (true) {
        fd_set set; FD_ZERO(&set); FD_SET(ls, &set);
        struct timeval tv; tv.tv_sec = 1; tv.tv_usec = 0;
        int ready = select((int)ls + 1, &set, 0, 0, &tv);
        if (onTick) { apiLock.lock(); onTick(app); apiLock.unlock(); }
        if (ready <= 0) continue;
        sockaddr_in peer; 
#ifdef _WIN32
        int plen = sizeof peer;
#else
        socklen_t plen = sizeof peer;
#endif
        sock_t c = accept(ls, (sockaddr*)&peer, &plen);
        if (c == BAD_SOCK) continue;
        char ipText[64] = "0.0.0.0";
        inet_ntop(AF_INET, &peer.sin_addr, ipText, sizeof ipText);
        bool busy;
        { std::lock_guard<std::mutex> g(activeLock); busy = active >= app.cfg.maxConnections; if (!busy) active++; }
        if (busy) { sendRawError(c, 503, "SERVER_BUSY", "The server is busy. Please try again."); closeSock(c); continue; }
        std::thread(connectionThread, this, (long long)c, std::string(ipText)).detach();
    }
}
