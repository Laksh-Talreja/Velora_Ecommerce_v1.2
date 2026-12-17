// rate_limiter.h - sliding-window counters and login lockouts, all kept in memory.
#ifndef VELORA_RATE_LIMITER_H
#define VELORA_RATE_LIMITER_H

#include <map>
#include <string>
#include <vector>

struct LockInfo { long long until; int level; };

class RateLimiter {
public:
    // Counts one hit for 'key' in the last windowSec seconds. Returns false (and a wait time) when over the limit.
    bool consume(const std::string& key, int limit, int windowSec, long long now, int& retryAfter);
    // Looks without counting.
    bool wouldAllow(const std::string& key, int limit, int windowSec, long long now, int& retryAfter);
    void add(const std::string& key, long long now);                  // count one hit unconditionally
    int count(const std::string& key, int windowSec, long long now);  // hits inside the window
    void reset(const std::string& key);
    // Lockout: 60 s after the limit, doubling each time, up to 15 minutes.
    bool isLocked(const std::string& key, long long now, int& retryAfter);
    void startLock(const std::string& key, long long now);
    void clearLock(const std::string& key);
    void sweep(long long now);                                         // drop old entries (memory)
private:
    std::map<std::string, std::vector<long long> > hits;
    std::map<std::string, LockInfo> locks;
};

#endif
