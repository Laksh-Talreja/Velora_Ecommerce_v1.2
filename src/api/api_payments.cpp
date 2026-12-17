// api_payments.cpp - payment redirect page and provider return endpoints (no login: the provider's browser sends the customer here).
#include "api_common.h"
#include "api_handlers.h"
#include "../infra/utils.h"
#include "../managers/payment_manager.h"

static std::string pget(const PathParams& pp, const char* k) { PathParams::const_iterator it = pp.find(k); return it == pp.end() ? "" : it->second; }

static std::map<std::string, std::string> parseForm(const std::string& body) {
    std::map<std::string, std::string> m;
    size_t i = 0;
    while (i <= body.size() && m.size() < 60) {
        size_t amp = body.find('&', i); if (amp == std::string::npos) amp = body.size();
        std::string pair = body.substr(i, amp - i); size_t eq = pair.find('=');
        if (eq != std::string::npos) { std::string v = pair.substr(eq + 1); for (size_t k = 0; k < v.size(); k++) if (v[k] == '+') v[k] = ' '; m[urlDecode(pair.substr(0, eq))] = urlDecode(v); }
        i = amp + 1;
    }
    return m;
}

void hPaymentGo(AppContext& app, const HttpRequest& rq, const PathParams& pp, HttpResponse& rs) {
    std::map<std::string, std::string>::const_iterator t = rq.query.find("t");
    renderPaymentRedirect(app, pget(pp, "ref"), t == rq.query.end() ? "" : t->second, rs);
}

void hJazzCashReturn(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) {
    handleJazzCashReturn(app, parseForm(rq.body), rs);
}

void hEasypaisaReturn(AppContext& app, const HttpRequest& rq, const PathParams&, HttpResponse& rs) {
    std::map<std::string, std::string> m = rq.query;
    if (rq.method == "POST") { std::map<std::string, std::string> f = parseForm(rq.body); m.insert(f.begin(), f.end()); }
    handleEasypaisaReturn(app, m, rs);
}
