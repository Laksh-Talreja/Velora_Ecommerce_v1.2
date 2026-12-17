// utils.cpp - helper functions. Time uses hand-written calendar maths so it is identical on every OS.
#include "utils.h"
#include <ctime>
#include <cstdio>
#include <cstdlib>

// Removes spaces and tabs from both ends.
std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) a++;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) b--;
    return s.substr(a, b - a);
}

std::string toLower(const std::string& s) {
    std::string out = s;
    for (size_t i = 0; i < out.size(); i++)
        if (out[i] >= 'A' && out[i] <= 'Z') out[i] = (char)(out[i] - 'A' + 'a');
    return out;
}

// Splits on one character. "a,,b" gives three parts.
std::vector<std::string> split(const std::string& s, char sep) {
    std::vector<std::string> parts;
    std::string cur;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == sep) { parts.push_back(cur); cur.clear(); }
        else cur += s[i];
    }
    parts.push_back(cur);
    return parts;
}

std::string join(const std::vector<std::string>& parts, const std::string& sep) {
    std::string out;
    for (size_t i = 0; i < parts.size(); i++) { if (i) out += sep; out += parts[i]; }
    return out;
}

bool startsWith(const std::string& s, const std::string& prefix) {
    return s.size() >= prefix.size() && s.compare(0, prefix.size(), prefix) == 0;
}
bool contains(const std::string& s, const std::string& part) { return s.find(part) != std::string::npos; }

// Drops control characters (below space and DEL). Newlines survive when keepNewline is true.
std::string stripControl(const std::string& s, bool keepNewline) {
    std::string out;
    for (size_t i = 0; i < s.size(); i++) {
        unsigned char c = (unsigned char)s[i];
        if (c == '\n' && keepNewline) { out += '\n'; continue; }
        if (c == '\t') { out += ' '; continue; }
        if (c < 32 || c == 127) continue;
        out += (char)c;
    }
    return out;
}

// Parses an optional minus sign and digits (at most 18). No decimals, no spaces.
bool parseIntSafe(const std::string& s, long long& out) {
    if (s.empty() || s.size() > 18) return false;
    size_t i = 0;
    bool neg = false;
    if (s[0] == '-') { neg = true; i = 1; if (s.size() == 1) return false; }
    long long v = 0;
    for (; i < s.size(); i++) {
        if (s[i] < '0' || s[i] > '9') return false;
        v = v * 10 + (s[i] - '0');
    }
    out = neg ? -v : v;
    return true;
}

static int hexValue(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

// Decodes %20 and + in a query string.
std::string urlDecode(const std::string& s) {
    std::string out;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '+') out += ' ';
        else if (s[i] == '%' && i + 2 < s.size() && hexValue(s[i + 1]) >= 0 && hexValue(s[i + 2]) >= 0) {
            out += (char)(hexValue(s[i + 1]) * 16 + hexValue(s[i + 2]));
            i += 2;
        } else out += s[i];
    }
    return out;
}

// a***@example.com
std::string maskEmail(const std::string& email) {
    size_t at = email.find('@');
    if (at == std::string::npos || at == 0) return "***";
    return email.substr(0, 1) + "***" + email.substr(at);
}

// CSV injection guard: text that a spreadsheet could run as a formula gets a leading '.
std::string csvSafeText(const std::string& s) {
    if (s.empty()) return s;
    char c = s[0];
    if (c == '=' || c == '+' || c == '-' || c == '@' || c == '\t' || c == '\r') return "'" + s;
    return s;
}

long long nowEpoch() { return (long long)std::time(0); }

// Days since 1970-01-01 for a calendar date (Howard Hinnant's algorithm).
static long long daysFromCivil(long long y, int m, int d) {
    y -= m <= 2;
    long long era = (y >= 0 ? y : y - 399) / 400;
    long long yoe = y - era * 400;
    long long doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    long long doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

// Calendar date for a day count since 1970-01-01.
static void civilFromDays(long long z, long long& y, int& m, int& d) {
    z += 719468;
    long long era = (z >= 0 ? z : z - 146096) / 146097;
    long long doe = z - era * 146097;
    long long yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    y = yoe + era * 400;
    long long doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    long long mp = (5 * doy + 2) / 153;
    d = (int)(doy - (153 * mp + 2) / 5 + 1);
    m = (int)(mp < 10 ? mp + 3 : mp - 9);
    y += m <= 2;
}

static long long floorDiv(long long a, long long b) { return a / b - ((a % b != 0) && ((a < 0) != (b < 0))); }

std::string epochToIso(long long epoch) {
    long long days = floorDiv(epoch, 86400);
    long long rest = epoch - days * 86400;
    long long y; int m, d;
    civilFromDays(days, y, m, d);
    char buf[40];
    std::snprintf(buf, sizeof buf, "%04lld-%02d-%02dT%02d:%02d:%02dZ", y, m, d,
                  (int)(rest / 3600), (int)((rest % 3600) / 60), (int)(rest % 60));
    return buf;
}

// Parses 2026-12-02T10:30:00Z.
bool isoToEpoch(const std::string& iso, long long& out) {
    int y, mo, d, h, mi, s;
    if (iso.size() != 20 || std::sscanf(iso.c_str(), "%4d-%2d-%2dT%2d:%2d:%2dZ", &y, &mo, &d, &h, &mi, &s) != 6) return false;
    if (mo < 1 || mo > 12 || d < 1 || d > 31 || h > 23 || mi > 59 || s > 60) return false;
    out = daysFromCivil(y, mo, d) * 86400 + h * 3600 + mi * 60 + s;
    return true;
}

std::string nowIso() { return epochToIso(nowEpoch()); }

std::string epochToLocalDate(long long epoch, int offsetMinutes) {
    return epochToIso(epoch + (long long)offsetMinutes * 60).substr(0, 10);
}

// Store-local calendar date of an ISO timestamp; "" if the timestamp is damaged.
std::string isoToLocalDate(const std::string& iso, int offsetMinutes) {
    long long e;
    if (!isoToEpoch(iso, e)) return "";
    return epochToLocalDate(e, offsetMinutes);
}

bool isValidDate(const std::string& ymd) {
    int y, m, d;
    if (ymd.size() != 10 || ymd[4] != '-' || ymd[7] != '-') return false;
    if (std::sscanf(ymd.c_str(), "%4d-%2d-%2d", &y, &m, &d) != 3) return false;
    if (m < 1 || m > 12 || d < 1 || d > 31) return false;
    long long yy; int mm, dd;
    civilFromDays(daysFromCivil(y, m, d), yy, mm, dd);
    return yy == y && mm == m && dd == d;   // rejects 2026-02-31
}

static long long ymdToDays(const std::string& ymd) {
    int y = 1970, m = 1, d = 1;
    std::sscanf(ymd.c_str(), "%4d-%2d-%2d", &y, &m, &d);
    return daysFromCivil(y, m, d);
}

std::string addDays(const std::string& ymd, int days) {
    long long y; int m, d;
    civilFromDays(ymdToDays(ymd) + days, y, m, d);
    char buf[16];
    std::snprintf(buf, sizeof buf, "%04lld-%02d-%02d", y, m, d);
    return buf;
}

int daysBetween(const std::string& fromYmd, const std::string& toYmd) {
    return (int)(ymdToDays(toYmd) - ymdToDays(fromYmd));
}

// Local midnight of 'from' and of the day after 'to', expressed in UTC.
void localDateToUtcRange(const std::string& from, const std::string& to, int offsetMinutes,
                         std::string& fromIso, std::string& toIsoExclusive) {
    long long a = ymdToDays(from) * 86400 - (long long)offsetMinutes * 60;
    long long b = (ymdToDays(to) + 1) * 86400 - (long long)offsetMinutes * 60;
    fromIso = epochToIso(a);
    toIsoExclusive = epochToIso(b);
}

// Highest number among IDs that start with the prefix, plus one, zero-padded.
std::string makeNextId(const std::string& prefix, const std::vector<std::string>& existing, int width) {
    long long best = 0;
    for (size_t i = 0; i < existing.size(); i++) {
        if (!startsWith(existing[i], prefix)) continue;
        long long n;
        if (parseIntSafe(existing[i].substr(prefix.size()), n) && n > best) best = n;
    }
    char buf[32];
    std::snprintf(buf, sizeof buf, "%0*lld", width, best + 1);
    return prefix + buf;
}

bool isValidIdFormat(const std::string& s) {
    if (s.empty() || s.size() > 40) return false;
    for (size_t i = 0; i < s.size(); i++) {
        char c = s[i];
        bool ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
        if (!ok) return false;
    }
    return true;
}

// Guest session IDs look like s_3f9a0c4be1d27a58 (the frontend sends 16 hex characters).
bool isGuestSessionId(const std::string& s) {
    if (s.size() < 18 || s.size() > 50 || s[0] != 's' || s[1] != '_') return false;
    for (size_t i = 2; i < s.size(); i++) if (hexValue(s[i]) < 0 || (s[i] >= 'A' && s[i] <= 'F')) return false;
    return true;
}

// One @, text before it, a dot in the domain, no spaces, at most 120 characters.
bool isValidEmail(const std::string& e) {
    if (e.empty() || e.size() > 120) return false;
    size_t at = e.find('@');
    if (at == std::string::npos || at == 0 || e.find('@', at + 1) != std::string::npos) return false;
    std::string domain = e.substr(at + 1);
    size_t dot = domain.rfind('.');
    if (dot == std::string::npos || dot == 0 || domain.size() - dot - 1 < 2) return false;   // a dot, then 2+ letters
    for (size_t i = 0; i < e.size(); i++) {
        unsigned char c = (unsigned char)e[i];
        if (c <= 32 || c == 127 || c == '<' || c == '>' || c == ',' || c == ';' || c == '"') return false;
    }
    return true;
}

bool isAllDigits(const std::string& s) {
    if (s.empty()) return false;
    for (size_t i = 0; i < s.size(); i++) if (s[i] < '0' || s[i] > '9') return false;
    return true;
}

// Accepts 03XXXXXXXXX or +923XXXXXXXXX (spaces and dashes ignored) and returns 03XXXXXXXXX.
bool normalisePkPhone(const std::string& in, std::string& out) {
    std::string t;
    for (size_t i = 0; i < in.size(); i++) if (in[i] != ' ' && in[i] != '-') t += in[i];
    if (startsWith(t, "+92")) t = "0" + t.substr(3);
    if (t.size() != 11 || t.compare(0, 2, "03") != 0 || !isAllDigits(t)) return false;
    out = t;
    return true;
}

// 8-64 characters with at least one letter and one number.
bool isStrongPassword(const std::string& pw) {
    if (pw.size() < 8 || pw.size() > 64) return false;
    bool letter = false, digit = false;
    for (size_t i = 0; i < pw.size(); i++) {
        char c = pw[i];
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')) letter = true;
        if (c >= '0' && c <= '9') digit = true;
    }
    return letter && digit;
}

PageInfo makePage(const std::string& pageText, const std::string& sizeText, int total, int defaultSize, int maxSize) {
    long long size = defaultSize, page = 1;
    if (!pageText.empty()) parseIntSafe(pageText, page);
    if (!sizeText.empty()) parseIntSafe(sizeText, size);
    if (size < 1 || size > maxSize) size = (size > maxSize) ? maxSize : defaultSize;
    PageInfo p;
    p.pageSize = (int)size; p.total = total;
    p.totalPages = total == 0 ? 1 : (int)((total + size - 1) / size);
    if (page < 1) page = 1;
    if (page > p.totalPages) page = p.totalPages;
    p.page = (int)page;
    p.start = (int)((page - 1) * size);
    p.end = p.start + p.pageSize < total ? p.start + p.pageSize : total;
    return p;
}
