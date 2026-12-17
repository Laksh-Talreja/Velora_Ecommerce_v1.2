// utils.h - string helpers, time helpers, ID generators and validators.
#ifndef VELORA_UTILS_H
#define VELORA_UTILS_H

#include <string>
#include <vector>

std::string trim(const std::string& s);
std::string toLower(const std::string& s);
std::vector<std::string> split(const std::string& s, char sep);
std::string join(const std::vector<std::string>& parts, const std::string& sep);
bool startsWith(const std::string& s, const std::string& prefix);
bool contains(const std::string& s, const std::string& part);
std::string stripControl(const std::string& s, bool keepNewline);   // removes control characters
bool parseIntSafe(const std::string& s, long long& out);            // whole numbers only
std::string urlDecode(const std::string& s);
std::string maskEmail(const std::string& email);                    // a***@example.com
std::string csvSafeText(const std::string& s);                      // prefixes ' for =,+,-,@,tab,CR

// ---- time (all stored times are UTC ISO 8601) ----
long long nowEpoch();                                   // seconds since 1970
std::string epochToIso(long long epoch);                // 2026-12-02T10:30:00Z
bool isoToEpoch(const std::string& iso, long long& out);
std::string nowIso();
std::string isoToLocalDate(const std::string& iso, int offsetMinutes);   // YYYY-MM-DD in store time
std::string epochToLocalDate(long long epoch, int offsetMinutes);
bool isValidDate(const std::string& ymd);               // YYYY-MM-DD
// Converts a local date range to UTC ISO strings: [fromIso, toIso) (to = start of the day after).
void localDateToUtcRange(const std::string& from, const std::string& to, int offsetMinutes,
                         std::string& fromIso, std::string& toIsoExclusive);
std::string addDays(const std::string& ymd, int days);  // YYYY-MM-DD plus/minus days
int daysBetween(const std::string& fromYmd, const std::string& toYmd);

// ---- IDs ----
// Next ID = highest existing number + 1 (p001 -> p002). width = digits.
std::string makeNextId(const std::string& prefix, const std::vector<std::string>& existing, int width);
bool isValidIdFormat(const std::string& s);             // ^[A-Za-z0-9_-]{1,40}$
bool isGuestSessionId(const std::string& s);            // s_ + 16..48 hex characters

// ---- validators ----
bool isValidEmail(const std::string& email);
bool normalisePkPhone(const std::string& in, std::string& out);   // 03XXXXXXXXX
bool isStrongPassword(const std::string& pw);           // 8-64 chars, a letter and a digit
bool isAllDigits(const std::string& s);

// ---- paging (lists in the API) ----
struct PageInfo { int page, pageSize, total, totalPages, start, end; };   // items start..end-1 are on the page
// Reads page/pageSize from a query map and corrects bad values (never an error).
PageInfo makePage(const std::string& pageText, const std::string& sizeText, int total, int defaultSize, int maxSize);

#endif
