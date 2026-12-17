// http_server.h - a small hand-written HTTP/1.1 server on sockets (Winsock on Windows).
// One thread per connection; one global mutex protects all application data.
#ifndef VELORA_HTTP_SERVER_H
#define VELORA_HTTP_SERVER_H

#include <map>
#include <mutex>
#include <string>
#include <utility>
#include <vector>
#include "mail_sender.h"

struct AppContext;

struct HttpRequest {
    std::string method, path, body, clientIp;
    std::map<std::string, std::string> query;     // decoded
    std::map<std::string, std::string> headers;   // names in lower case
    bool tunnel;                                  // tunnel headers present (CF-Connecting-IP, X-Forwarded-*, Forwarded)
    std::mutex* lock;                             // the global lock (handlers may release it around slow work)
    HttpRequest() : tunnel(false), lock(0) {}
};

struct HttpResponse {
    int status;
    std::string contentType, body;
    std::vector<std::pair<std::string, std::string> > headers;
    std::vector<MailJob> mail;                    // sent after the lock is released
    HttpResponse() : status(200), contentType("application/json; charset=utf-8") {}
};

typedef std::map<std::string, std::string> PathParams;
typedef void (*HandlerFn)(AppContext&, const HttpRequest&, const PathParams&, HttpResponse&);
typedef void (*MailFailFn)(AppContext&, const MailJob&, HttpResponse&);
typedef void (*TickFn)(AppContext&);
// Called (under the lock) before a large body is read; returns false after filling the error answer.
typedef bool (*BigBodyGateFn)(AppContext&, const HttpRequest&, HttpResponse&);

struct Route { std::string method, pattern; HandlerFn fn; };

class Router {
public:
    void add(const std::string& method, const std::string& pattern, HandlerFn fn);
    // 0 = found, 404 = no such path, 405 = path exists with another method
    int find(const std::string& method, const std::string& path, HandlerFn& fn, PathParams& params) const;
private:
    std::vector<Route> routes;
};

// JSON helpers used by every layer that answers a request.
void sendJsonOk(HttpResponse& rs, const std::string& dataJson, int status = 200);
void sendJsonError(HttpResponse& rs, int status, const std::string& code, const std::string& message,
                   const std::string& field = "", const std::string& detailsJson = "");

class HttpServer {
public:
    HttpServer(AppContext& app, Router& router);
    bool start(std::string& errorOut);     // bind + listen
    void run();                            // loops forever
    MailFailFn onMailFailed;
    TickFn onTick;
    BigBodyGateFn onBigBodyGate;
    std::mutex apiLock;
private:
    AppContext& app;
    Router& router;
    long long listenSocket;
    int active;
    std::mutex activeLock;
    void serveConnection(long long client, const std::string& ip);
    friend void connectionThread(HttpServer* self, long long client, std::string ip);
    void handleRequest(HttpRequest& rq, HttpResponse& rs);
    void handleApi(HttpRequest& rq, HttpResponse& rs);
};

// Shared with the static-file code and tests.
std::string mimeFor(const std::string& path);

#endif
