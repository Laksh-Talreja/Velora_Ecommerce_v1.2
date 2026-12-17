// crypto.cpp - SHA-256 (64 rounds), HMAC, PBKDF2 and OS random numbers.
#include "crypto.h"
#include <cstdio>
#include <cstring>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#include <bcrypt.h>
#endif

// ---------------- SHA-256 ----------------
static const unsigned int K256[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};

// Running SHA-256 state (so HMAC can reuse the key blocks).
struct Sha256 {
    unsigned int h[8];
    unsigned char block[64];
    size_t blockLen;
    unsigned long long total;
};

static unsigned int rotr(unsigned int x, int n) { return (x >> n) | (x << (32 - n)); }

// Processes one 64-byte block: build the 64-word schedule, run 64 rounds.
static void sha256Block(Sha256& s, const unsigned char* p) {
    unsigned int w[64];
    for (int i = 0; i < 16; i++)
        w[i] = ((unsigned int)p[i * 4] << 24) | ((unsigned int)p[i * 4 + 1] << 16) | ((unsigned int)p[i * 4 + 2] << 8) | p[i * 4 + 3];
    for (int i = 16; i < 64; i++) {
        unsigned int s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
        unsigned int s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    unsigned int a = s.h[0], b = s.h[1], c = s.h[2], d = s.h[3], e = s.h[4], f = s.h[5], g = s.h[6], h = s.h[7];
    for (int i = 0; i < 64; i++) {
        unsigned int S1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
        unsigned int ch = (e & f) ^ ((~e) & g);
        unsigned int t1 = h + S1 + ch + K256[i] + w[i];
        unsigned int S0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
        unsigned int maj = (a & b) ^ (a & c) ^ (b & c);
        unsigned int t2 = S0 + maj;
        h = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
    }
    s.h[0] += a; s.h[1] += b; s.h[2] += c; s.h[3] += d; s.h[4] += e; s.h[5] += f; s.h[6] += g; s.h[7] += h;
}

static void sha256Init(Sha256& s) {
    static const unsigned int init[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    for (int i = 0; i < 8; i++) s.h[i] = init[i];
    s.blockLen = 0; s.total = 0;
}

static void sha256Update(Sha256& s, const unsigned char* data, size_t len) {
    s.total += len;
    for (size_t i = 0; i < len; i++) {
        s.block[s.blockLen++] = data[i];
        if (s.blockLen == 64) { sha256Block(s, s.block); s.blockLen = 0; }
    }
}

// Pads (0x80, zeros, 64-bit bit-length) and writes the 32-byte digest.
static void sha256Final(Sha256& s, unsigned char out[32]) {
    unsigned long long bits = s.total * 8;
    unsigned char pad = 0x80;
    sha256Update(s, &pad, 1);
    unsigned char zero = 0;
    while (s.blockLen != 56) sha256Update(s, &zero, 1);
    unsigned char lenBytes[8];
    for (int i = 0; i < 8; i++) lenBytes[i] = (unsigned char)(bits >> (56 - 8 * i));
    sha256Update(s, lenBytes, 8);
    for (int i = 0; i < 8; i++) {
        out[i * 4] = (unsigned char)(s.h[i] >> 24); out[i * 4 + 1] = (unsigned char)(s.h[i] >> 16);
        out[i * 4 + 2] = (unsigned char)(s.h[i] >> 8); out[i * 4 + 3] = (unsigned char)s.h[i];
    }
}

void sha256Raw(const unsigned char* data, size_t len, unsigned char out[32]) {
    Sha256 s; sha256Init(s);
    sha256Update(s, data, len);
    sha256Final(s, out);
}

std::string bytesToHex(const unsigned char* data, size_t len) {
    static const char* digits = "0123456789abcdef";
    std::string out;
    for (size_t i = 0; i < len; i++) { out += digits[data[i] >> 4]; out += digits[data[i] & 15]; }
    return out;
}

std::string sha256Hex(const std::string& text) {
    unsigned char out[32];
    sha256Raw((const unsigned char*)text.data(), text.size(), out);
    return bytesToHex(out, 32);
}

static int nibble(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

bool hexToBytes(const std::string& hex, unsigned char* out, size_t maxLen, size_t& outLen) {
    if (hex.size() % 2 != 0 || hex.size() / 2 > maxLen) return false;
    for (size_t i = 0; i < hex.size() / 2; i++) {
        int a = nibble(hex[2 * i]), b = nibble(hex[2 * i + 1]);
        if (a < 0 || b < 0) return false;
        out[i] = (unsigned char)(a * 16 + b);
    }
    outLen = hex.size() / 2;
    return true;
}

// ---------------- HMAC ----------------
// Prepares the inner and outer states of HMAC (key block XOR 0x36 / 0x5c).
static void hmacStates(const unsigned char* key, size_t keyLen, Sha256& inner, Sha256& outer) {
    unsigned char k[64];
    std::memset(k, 0, 64);
    if (keyLen > 64) sha256Raw(key, keyLen, k); else if (keyLen) std::memcpy(k, key, keyLen);
    unsigned char ipad[64], opad[64];
    for (int i = 0; i < 64; i++) { ipad[i] = (unsigned char)(k[i] ^ 0x36); opad[i] = (unsigned char)(k[i] ^ 0x5c); }
    sha256Init(inner); sha256Update(inner, ipad, 64);
    sha256Init(outer); sha256Update(outer, opad, 64);
}

void hmacSha256(const unsigned char* key, size_t keyLen, const unsigned char* msg, size_t msgLen, unsigned char out[32]) {
    Sha256 inner, outer;
    hmacStates(key, keyLen, inner, outer);
    unsigned char innerHash[32];
    sha256Update(inner, msg, msgLen);
    sha256Final(inner, innerHash);
    sha256Update(outer, innerHash, 32);
    sha256Final(outer, out);
}

// ---------------- PBKDF2 ----------------
// Hand-written PBKDF2-HMAC-SHA256. The two HMAC key states are computed once, so each
// iteration costs only two SHA-256 blocks.
void pbkdf2Portable(const std::string& password, const unsigned char* salt, size_t saltLen,
                    unsigned int iterations, unsigned char* out, size_t outLen) {
    Sha256 inner0, outer0;
    hmacStates((const unsigned char*)password.data(), password.size(), inner0, outer0);
    size_t done = 0;
    for (unsigned int blockNo = 1; done < outLen; blockNo++) {
        unsigned char u[32], t[32], idx[4];
        idx[0] = (unsigned char)(blockNo >> 24); idx[1] = (unsigned char)(blockNo >> 16);
        idx[2] = (unsigned char)(blockNo >> 8); idx[3] = (unsigned char)blockNo;
        Sha256 in = inner0, ou = outer0;                 // U1 = HMAC(password, salt || blockNo)
        sha256Update(in, salt, saltLen); sha256Update(in, idx, 4);
        sha256Final(in, u);
        sha256Update(ou, u, 32); sha256Final(ou, u);
        std::memcpy(t, u, 32);
        for (unsigned int i = 1; i < iterations; i++) {  // U(i) = HMAC(password, U(i-1)); T ^= U(i)
            in = inner0; ou = outer0;
            sha256Update(in, u, 32); sha256Final(in, u);
            sha256Update(ou, u, 32); sha256Final(ou, u);
            for (int k = 0; k < 32; k++) t[k] ^= u[k];
        }
        size_t take = outLen - done < 32 ? outLen - done : 32;
        std::memcpy(out + done, t, take);
        done += take;
    }
}

// Windows CNG PBKDF2 (BCryptDeriveKeyPBKDF2). Not available on Linux.
bool pbkdf2Native(const std::string& password, const unsigned char* salt, size_t saltLen,
                  unsigned int iterations, unsigned char* out, size_t outLen) {
#ifdef _WIN32
    BCRYPT_ALG_HANDLE alg = 0;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, 0, BCRYPT_ALG_HANDLE_HMAC_FLAG) != 0) return false;
    long status = BCryptDeriveKeyPBKDF2(alg, (PUCHAR)password.data(), (ULONG)password.size(), (PUCHAR)salt, (ULONG)saltLen,
                                        iterations, out, (ULONG)outLen, 0);
    BCryptCloseAlgorithmProvider(alg, 0);
    return status == 0;
#else
    (void)password; (void)salt; (void)saltLen; (void)iterations; (void)out; (void)outLen;
    return false;
#endif
}

bool pbkdf2Hmac(const std::string& password, const unsigned char* salt, size_t saltLen,
                unsigned int iterations, unsigned char* out, size_t outLen) {
#ifdef _WIN32
    return pbkdf2Native(password, salt, saltLen, iterations, out, outLen);
#else
    pbkdf2Portable(password, salt, saltLen, iterations, out, outLen);
    return true;
#endif
}

// ---------------- random bytes ----------------
// Operating-system random source only. There is no fallback to a predictable generator.
bool randomBytes(unsigned char* buf, size_t n) {
#ifdef _WIN32
    return BCryptGenRandom(0, buf, (ULONG)n, BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0;
#else
    std::FILE* f = std::fopen("/dev/urandom", "rb");
    if (!f) return false;
    size_t got = std::fread(buf, 1, n, f);
    std::fclose(f);
    return got == n;
#endif
}

// Constant-time comparison: always looks at every byte of the longer string.
bool secureEquals(const std::string& a, const std::string& b) {
    unsigned int diff = (unsigned int)(a.size() ^ b.size());
    size_t n = a.size() > b.size() ? a.size() : b.size();
    for (size_t i = 0; i < n; i++) {
        unsigned char x = i < a.size() ? (unsigned char)a[i] : 0;
        unsigned char y = i < b.size() ? (unsigned char)b[i] : 0;
        diff |= (unsigned int)(x ^ y);
    }
    return diff == 0;
}


// ---------------- AES-128 (FIPS-197), encryption only ----------------
static unsigned char SBOX[256];
static bool sboxReady = false;
static unsigned char xtime(unsigned char x) { return (unsigned char)((x << 1) ^ ((x & 0x80) ? 0x1b : 0)); }
static void initSbox() {
    if (sboxReady) return;
    unsigned char p = 1, q = 1;
    do {                                                 // generate the S-box from GF(2^8) inverses
        p = (unsigned char)(p ^ (p << 1) ^ ((p & 0x80) ? 0x1b : 0));
        q ^= (unsigned char)(q << 1); q ^= (unsigned char)(q << 2); q ^= (unsigned char)(q << 4); if (q & 0x80) q ^= 0x09;
        unsigned char x = (unsigned char)(q ^ ((q << 1) | (q >> 7)) ^ ((q << 2) | (q >> 6)) ^ ((q << 3) | (q >> 5)) ^ ((q << 4) | (q >> 4)));
        SBOX[p] = (unsigned char)(x ^ 0x63);
    } while (p != 1);
    SBOX[0] = 0x63;
    sboxReady = true;
}

static void expandKey(const unsigned char key[16], unsigned char rk[176]) {
    initSbox();
    for (int i = 0; i < 16; i++) rk[i] = key[i];
    unsigned char rcon = 1;
    for (int i = 16; i < 176; i += 4) {
        unsigned char t[4] = { rk[i - 4], rk[i - 3], rk[i - 2], rk[i - 1] };
        if (i % 16 == 0) {
            unsigned char a = t[0]; t[0] = (unsigned char)(SBOX[t[1]] ^ rcon); t[1] = SBOX[t[2]]; t[2] = SBOX[t[3]]; t[3] = SBOX[a];
            rcon = xtime(rcon);
        }
        for (int k = 0; k < 4; k++) rk[i + k] = (unsigned char)(rk[i - 16 + k] ^ t[k]);
    }
}

void aes128EncryptBlock(const unsigned char key[16], const unsigned char in[16], unsigned char out[16]) {
    unsigned char rk[176], s[16];
    expandKey(key, rk);
    for (int i = 0; i < 16; i++) s[i] = (unsigned char)(in[i] ^ rk[i]);
    for (int round = 1; round <= 10; round++) {
        unsigned char t[16];
        for (int i = 0; i < 16; i++) t[i] = SBOX[s[i]];                         // SubBytes
        unsigned char u[16];                                                    // ShiftRows (column-major state)
        for (int c = 0; c < 4; c++) for (int r = 0; r < 4; r++) u[c * 4 + r] = t[((c + r) % 4) * 4 + r];
        if (round < 10) {                                                       // MixColumns
            for (int c = 0; c < 4; c++) {
                unsigned char* a = u + c * 4;
                unsigned char a0 = a[0], a1 = a[1], a2 = a[2], a3 = a[3];
                a[0] = (unsigned char)(xtime(a0) ^ (xtime(a1) ^ a1) ^ a2 ^ a3);
                a[1] = (unsigned char)(a0 ^ xtime(a1) ^ (xtime(a2) ^ a2) ^ a3);
                a[2] = (unsigned char)(a0 ^ a1 ^ xtime(a2) ^ (xtime(a3) ^ a3));
                a[3] = (unsigned char)((xtime(a0) ^ a0) ^ a1 ^ a2 ^ xtime(a3));
            }
        }
        for (int i = 0; i < 16; i++) s[i] = (unsigned char)(u[i] ^ rk[round * 16 + i]);
    }
    for (int i = 0; i < 16; i++) out[i] = s[i];
}

bool aes128EcbEncrypt(const std::string& key16, const std::string& plain, std::string& cipherOut) {
    cipherOut.clear();
    if (key16.size() != 16) return false;
    std::string data = plain;
    size_t pad = 16 - (data.size() % 16);
    data.append(pad, (char)pad);
    unsigned char key[16]; for (int i = 0; i < 16; i++) key[i] = (unsigned char)key16[i];
    for (size_t off = 0; off < data.size(); off += 16) {
        unsigned char out[16];
        aes128EncryptBlock(key, (const unsigned char*)data.data() + off, out);
        cipherOut.append((const char*)out, 16);
    }
    return true;
}

std::string base64EncodeBytes(const unsigned char* d, size_t n) {
    static const char* T = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    for (size_t i = 0; i < n; i += 3) {
        unsigned v = (unsigned)d[i] << 16 | (i + 1 < n ? (unsigned)d[i + 1] << 8 : 0) | (i + 2 < n ? (unsigned)d[i + 2] : 0);
        out += T[(v >> 18) & 63]; out += T[(v >> 12) & 63];
        out += i + 1 < n ? T[(v >> 6) & 63] : '='; out += i + 2 < n ? T[v & 63] : '=';
    }
    return out;
}
std::string base64Encode(const std::string& raw) { return base64EncodeBytes((const unsigned char*)raw.data(), raw.size()); }
