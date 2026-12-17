// security.cpp - password hashing, tokens and the crypto self test.
#include "security.h"
#include "crypto.h"
#include "utils.h"
#include <cstdio>
#include <cstring>
#include <vector>

std::string randomHex(int n) {
    std::vector<unsigned char> buf((size_t)(n + 1) / 2 + 1);
    if (!randomBytes(&buf[0], buf.size())) return "";
    return bytesToHex(&buf[0], buf.size()).substr(0, (size_t)n);
}

std::string makeSalt() { return randomHex(32); }
std::string makeToken() { return randomHex(64); }
std::string tokenKey(const std::string& token) { return sha256Hex(token); }

// Six digits chosen with rejection sampling so every digit is equally likely.
std::string makeOtpCode() {
    std::string code;
    while (code.size() < 6) {
        unsigned char b;
        if (!randomBytes(&b, 1)) return "";
        if (b >= 250) continue;               // 250 is a multiple of 10: reject 250..255
        code += (char)('0' + b % 10);
    }
    return code;
}

// PBKDF2-HMAC-SHA256 with a fresh 16-byte salt and a 32-byte output.
std::string hashPassword(const std::string& password, unsigned int iterations) {
    unsigned char salt[16], out[32];
    if (!randomBytes(salt, 16)) return "";
    if (!pbkdf2Hmac(password, salt, 16, iterations, out, 32)) return "";
    char head[48];
    std::snprintf(head, sizeof head, "pbkdf2-sha256$%u$", iterations);
    return std::string(head) + bytesToHex(salt, 16) + "$" + bytesToHex(out, 32);
}

// Splits a stored hash into iterations, salt and hash. False if it is damaged.
static bool parseStored(const std::string& stored, unsigned int& iterations, unsigned char* salt, size_t& saltLen, std::string& hashHex) {
    std::vector<std::string> p = split(stored, '$');
    long long it;
    if (p.size() != 4 || p[0] != "pbkdf2-sha256" || !parseIntSafe(p[1], it) || it < 1 || it > 10000000) return false;
    if (!hexToBytes(p[2], salt, 64, saltLen) || p[3].size() != 64) return false;
    iterations = (unsigned int)it;
    hashHex = p[3];
    return true;
}

bool verifyPassword(const std::string& stored, const std::string& password) {
    unsigned int iterations; unsigned char salt[64], out[32]; size_t saltLen; std::string want;
    if (!parseStored(stored, iterations, salt, saltLen, want)) return false;
    if (!pbkdf2Hmac(password, salt, saltLen, iterations, out, 32)) return false;
    return secureEquals(bytesToHex(out, 32), want);
}

bool needsRehash(const std::string& stored, unsigned int wanted) {
    unsigned int iterations; unsigned char salt[64]; size_t saltLen; std::string want;
    if (!parseStored(stored, iterations, salt, saltLen, want)) return true;
    return iterations < wanted;
}

// Prints PASS/FAIL for one check and returns it.
static bool check(const char* name, bool ok) {
    std::printf("  [%s] %s\n", ok ? "PASS" : "FAIL", name);
    return ok;
}

// RFC 6070 / RFC 7914 vectors, SHA-256 vectors, secureEquals and random bytes.
bool runCryptoSelfTest() {
    bool all = true;
    all &= check("sha256(\"\")", sha256Hex("") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    all &= check("sha256(\"abc\")", sha256Hex("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    unsigned char mac[32];
    const char* data = "what do ya want for nothing?";
    hmacSha256((const unsigned char*)"Jefe", 4, (const unsigned char*)data, std::strlen(data), mac);
    all &= check("HMAC-SHA256 RFC 4231 case 2", bytesToHex(mac, 32) == "5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843");
    unsigned char dk[64];
    pbkdf2Portable("passwd", (const unsigned char*)"salt", 4, 1, dk, 64);
    all &= check("PBKDF2-HMAC-SHA256 RFC 7914 (passwd, salt, c=1)",
                 bytesToHex(dk, 64) == "55ac046e56e3089fec1691c22544b605f94185216dde0465e68b9d57c20dacbc49ca9cccf179b645991664b39d77ef317c71b845b1e30bd509112041d3a19783");
    pbkdf2Portable("Password", (const unsigned char*)"NaCl", 4, 80000, dk, 64);
    all &= check("PBKDF2-HMAC-SHA256 RFC 7914 (Password, NaCl, c=80000)",
                 bytesToHex(dk, 64) == "4ddcd8f60b98be21830cee5ef22701f9641a4418d04c0414aeff08876b34ab56a1d425a1225833549adb841b51c9b3176a272bdebba1d078478f62b397f33c8d");
    unsigned char a[32], b[32];
    all &= check("random bytes work", randomBytes(a, 32) && randomBytes(b, 32));
    all &= check("random bytes differ", std::memcmp(a, b, 32) != 0);
    all &= check("secureEquals", secureEquals("abc", "abc") && !secureEquals("abc", "abd") && !secureEquals("abc", "abcd"));
    std::string h = hashPassword("Velora#2026", 1000);
    all &= check("hashPassword + verifyPassword", !h.empty() && verifyPassword(h, "Velora#2026") && !verifyPassword(h, "velora#2026"));
    all &= check("needsRehash", needsRehash(h, 600000) && !needsRehash(h, 1000));
    std::string t = makeToken(), c = makeOtpCode();
    all &= check("token is 64 hex, code is 6 digits", t.size() == 64 && c.size() == 6 && isAllDigits(c));
    unsigned char nat[32];
    if (pbkdf2Native("passwd", (const unsigned char*)"salt", 4, 1000, nat, 32)) {
        unsigned char ref[32];
        pbkdf2Portable("passwd", (const unsigned char*)"salt", 4, 1000, ref, 32);
        all &= check("Windows CNG output equals hand-written PBKDF2", std::memcmp(nat, ref, 32) == 0);
    } else {
        std::printf("  [SKIP] Windows CNG comparison (not on Windows)\n");
    }
    return all;
}
