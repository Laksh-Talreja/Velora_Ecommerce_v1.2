// security.h - salts, tokens, OTP digits and password hashing (PBKDF2-HMAC-SHA256).
#ifndef VELORA_SECURITY_H
#define VELORA_SECURITY_H

#include <string>

// 16 random bytes as 32 hex characters. Returns "" if the OS random source fails.
std::string makeSalt();
// 32 random bytes as 64 hex characters (session tokens). Returns "" on failure.
std::string makeToken();
// n random hex characters (challenge IDs and so on). Returns "" on failure.
std::string randomHex(int n);
// A uniform random 6-digit code ("000000".."999999") by rejection sampling. "" on failure.
std::string makeOtpCode();
// What the server stores for a token: SHA-256(token). The raw token is never stored.
std::string tokenKey(const std::string& token);

// Returns "pbkdf2-sha256$<iterations>$<saltHex>$<hashHex>", or "" if random bytes fail.
std::string hashPassword(const std::string& password, unsigned int iterations);
// Checks a password against a stored string (constant-time compare of all 32 bytes).
bool verifyPassword(const std::string& stored, const std::string& password);
// True if the stored hash used fewer iterations than 'wanted' (re-hash after a good login).
bool needsRehash(const std::string& stored, unsigned int wanted);

// Hand-written self tests (SHA-256, HMAC, PBKDF2 vectors, random bytes). Prints results.
bool runCryptoSelfTest();

#endif
