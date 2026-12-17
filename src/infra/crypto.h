// crypto.h - hand-written SHA-256, HMAC-SHA256 and PBKDF2, plus OS random bytes.
// On Windows PBKDF2 and random bytes come from Windows CNG (bcrypt.dll, part of the OS).
// On Linux the hand-written PBKDF2 is used and random bytes come from /dev/urandom.
#ifndef VELORA_CRYPTO_H
#define VELORA_CRYPTO_H

#include <string>

// SHA-256 of text, as 64 lowercase hex characters.
std::string sha256Hex(const std::string& text);
// SHA-256 of raw bytes into out[32].
void sha256Raw(const unsigned char* data, size_t len, unsigned char out[32]);
// HMAC-SHA256 (RFC 2104) into out[32].
void hmacSha256(const unsigned char* key, size_t keyLen, const unsigned char* msg, size_t msgLen, unsigned char out[32]);
// PBKDF2-HMAC-SHA256 (RFC 8018), hand-written version (always available).
void pbkdf2Portable(const std::string& password, const unsigned char* salt, size_t saltLen,
                    unsigned int iterations, unsigned char* out, size_t outLen);
// PBKDF2 using the best implementation for this OS (CNG on Windows). Returns false on failure.
bool pbkdf2Hmac(const std::string& password, const unsigned char* salt, size_t saltLen,
                unsigned int iterations, unsigned char* out, size_t outLen);
// Windows CNG PBKDF2 only (returns false on Linux).
bool pbkdf2Native(const std::string& password, const unsigned char* salt, size_t saltLen,
                  unsigned int iterations, unsigned char* out, size_t outLen);

// Fills buf with n random bytes from the operating system. Returns false on failure (no fallback).
bool randomBytes(unsigned char* buf, size_t n);
std::string bytesToHex(const unsigned char* data, size_t len);
bool hexToBytes(const std::string& hex, unsigned char* out, size_t maxLen, size_t& outLen);
// Compares two strings without stopping at the first difference.
bool secureEquals(const std::string& a, const std::string& b);

// AES-128-ECB with PKCS#7 padding (needed by the Easypaisa Easypay request hash). key must be 16 bytes.
bool aes128EcbEncrypt(const std::string& key16, const std::string& plain, std::string& cipherOut);
// Raw single-block AES-128 encryption (for the FIPS-197 known-answer self test).
void aes128EncryptBlock(const unsigned char key[16], const unsigned char in[16], unsigned char out[16]);
std::string base64Encode(const std::string& raw);
std::string base64EncodeBytes(const unsigned char* d, size_t n);

#endif
