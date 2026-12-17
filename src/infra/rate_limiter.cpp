// rate_limiter.cpp - see rate_limiter.h.
#include "rate_limiter.h"

// Removes hits older than the window and returns how many are left.
int RateLimiter::count(const std::string& key, int windowSec, long long now) {
    std::map<std::string, std::vector<long long> >::iterator it = hits.find(key);
    if (it == hits.end()) return 0;
    std::vector<long long>& v = it->second;
    size_t keep = 0;
    for (size_t i = 0; i < v.size(); i++) if (v[i] > now - windowSec) v[keep++] = v[i];
    v.resize(keep);
    return (int)v.size();
}

void RateLimiter::add(const std::string& key, long long now) { hits[key].push_back(now); }

bool RateLimiter::wouldAllow(const std::string& key, int limit, int windowSec, long long now, int& retryAfter) {
    int n = count(key, windowSec, now);
    retryAfter = 0;
    if (n < limit) return true;
    long long oldest = hits[key].empty() ? now : hits[key][0];
    retryAfter = (int)(oldest + windowSec - now);
    if (retryAfter < 1) retryAfter = 1;
    return false;
}

bool RateLimiter::consume(const std::string& key, int limit, int windowSec, long long now, int& retryAfter) {
    if (!wouldAllow(key, limit, windowSec, now, retryAfter)) return false;
    add(key, now);
    return true;
}

void RateLimiter::reset(const std::string& key) { hits.erase(key); }

bool RateLimiter::isLocked(const std::string& key, long long now, int& retryAfter) {
    std::map<std::string, LockInfo>::iterator it = locks.find(key);
    retryAfter = 0;
    if (it == locks.end() || it->second.until <= now) return false;
    retryAfter = (int)(it->second.until - now);
    return true;
}

void RateLimiter::startLock(const std::string& key, long long now) {
    LockInfo& info = locks[key];
    int seconds = 60;
    for (int i = 0; i < info.level && seconds < 900; i++) seconds *= 2;
    if (seconds > 900) seconds = 900;
    info.until = now + seconds;
    info.level++;
}

void RateLimiter::clearLock(const std::string& key) { locks.erase(key); }

void RateLimiter::sweep(long long now) {
    for (std::map<std::string, std::vector<long long> >::iterator it = hits.begin(); it != hits.end();) {
        if (it->second.empty() || it->second.back() < now - 86400) hits.erase(it++); else ++it;
    }
    for (std::map<std::string, LockInfo>::iterator it = locks.begin(); it != locks.end();) {
        if (it->second.until < now - 3600) locks.erase(it++); else ++it;
    }
}
