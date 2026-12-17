// json.cpp - JSON writer and recursive-descent parser.
#include "json.h"
#include <cstdio>
#include <cstdlib>
#include <cmath>

// ---------------- writer ----------------
std::string jsonEscape(const std::string& s) {
    std::string out;
    for (size_t i = 0; i < s.size(); i++) {
        unsigned char c = (unsigned char)s[i];
        if (c == '"') out += "\\\"";
        else if (c == '\\') out += "\\\\";
        else if (c == '\n') out += "\\n";
        else if (c == '\r') out += "\\r";
        else if (c == '\t') out += "\\t";
        else if (c < 32) { char b[8]; std::snprintf(b, sizeof b, "\\u%04x", c); out += b; }
        else out += (char)c;
    }
    return out;
}

JsonWriter::JsonWriter() : afterKey(false) {}

// Writes a comma when the current container already has an item (but not right after a key).
void JsonWriter::comma() {
    if (afterKey) { afterKey = false; return; }
    if (!needComma.empty()) { if (needComma.back()) out += ','; needComma.back() = true; }
}

void JsonWriter::beginObject() { comma(); out += '{'; needComma.push_back(false); }
void JsonWriter::endObject() { out += '}'; needComma.pop_back(); }
void JsonWriter::beginArray() { comma(); out += '['; needComma.push_back(false); }
void JsonWriter::endArray() { out += ']'; needComma.pop_back(); }

void JsonWriter::key(const std::string& name) {
    comma();
    out += "\"" + jsonEscape(name) + "\":";
    afterKey = true;
}
void JsonWriter::str(const std::string& text) { comma(); out += "\"" + jsonEscape(text) + "\""; }
void JsonWriter::num(long long n) { comma(); out += std::to_string(n); }
void JsonWriter::real(double d, int decimals) {
    comma();
    char buf[48];
    std::snprintf(buf, sizeof buf, "%.*f", decimals, d);
    out += buf;
}
void JsonWriter::boolean(bool b) { comma(); out += b ? "true" : "false"; }
void JsonWriter::nullValue() { comma(); out += "null"; }
void JsonWriter::raw(const std::string& jsonText) { comma(); out += jsonText; }
void JsonWriter::kv(const std::string& name, const std::string& text) { key(name); str(text); }
void JsonWriter::kvNum(const std::string& name, long long n) { key(name); num(n); }
void JsonWriter::kvBool(const std::string& name, bool b) { key(name); boolean(b); }
void JsonWriter::kvNull(const std::string& name) { key(name); nullValue(); }
const std::string& JsonWriter::text() const { return out; }

// ---------------- parser ----------------
struct Parser {
    const std::string& s;
    size_t pos;
    explicit Parser(const std::string& text) : s(text), pos(0) {}
};

static bool parseValue(Parser& p, JsonValue& out, int depth);

static void skipSpace(Parser& p) {
    while (p.pos < p.s.size() && (p.s[p.pos] == ' ' || p.s[p.pos] == '\t' || p.s[p.pos] == '\n' || p.s[p.pos] == '\r')) p.pos++;
}

// Adds a Unicode code point to a string as UTF-8.
static void appendUtf8(std::string& out, unsigned int cp) {
    if (cp < 0x80) out += (char)cp;
    else if (cp < 0x800) { out += (char)(0xC0 | (cp >> 6)); out += (char)(0x80 | (cp & 0x3F)); }
    else if (cp < 0x10000) { out += (char)(0xE0 | (cp >> 12)); out += (char)(0x80 | ((cp >> 6) & 0x3F)); out += (char)(0x80 | (cp & 0x3F)); }
    else { out += (char)(0xF0 | (cp >> 18)); out += (char)(0x80 | ((cp >> 12) & 0x3F)); out += (char)(0x80 | ((cp >> 6) & 0x3F)); out += (char)(0x80 | (cp & 0x3F)); }
}

static bool readHex4(Parser& p, unsigned int& cp) {
    if (p.pos + 4 > p.s.size()) return false;
    cp = 0;
    for (int i = 0; i < 4; i++) {
        char c = p.s[p.pos++];
        cp <<= 4;
        if (c >= '0' && c <= '9') cp |= (unsigned)(c - '0');
        else if (c >= 'a' && c <= 'f') cp |= (unsigned)(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F') cp |= (unsigned)(c - 'A' + 10);
        else return false;
    }
    return true;
}

// Reads a quoted string (handles \n, \" and \uXXXX including surrogate pairs).
static bool parseString(Parser& p, std::string& out) {
    if (p.pos >= p.s.size() || p.s[p.pos] != '"') return false;
    p.pos++;
    while (p.pos < p.s.size()) {
        unsigned char c = (unsigned char)p.s[p.pos++];
        if (c == '"') return true;
        if (c < 32) return false;
        if (c != '\\') { out += (char)c; continue; }
        if (p.pos >= p.s.size()) return false;
        char e = p.s[p.pos++];
        if (e == 'n') out += '\n'; else if (e == 't') out += '\t'; else if (e == 'r') out += '\r';
        else if (e == 'b') out += '\b'; else if (e == 'f') out += '\f';
        else if (e == '"' || e == '\\' || e == '/') out += e;
        else if (e == 'u') {
            unsigned int cp;
            if (!readHex4(p, cp)) return false;
            if (cp >= 0xD800 && cp < 0xDC00) {    // high surrogate: needs a low one
                unsigned int lo;
                if (p.pos + 2 > p.s.size() || p.s[p.pos] != '\\' || p.s[p.pos + 1] != 'u') return false;
                p.pos += 2;
                if (!readHex4(p, lo) || lo < 0xDC00 || lo > 0xDFFF) return false;
                cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
            }
            appendUtf8(out, cp);
        } else return false;
    }
    return false;   // unterminated string
}

static bool parseNumber(Parser& p, JsonValue& out) {
    size_t start = p.pos;
    bool isInt = true;
    if (p.pos < p.s.size() && p.s[p.pos] == '-') p.pos++;
    size_t digits = 0;
    while (p.pos < p.s.size() && p.s[p.pos] >= '0' && p.s[p.pos] <= '9') { p.pos++; digits++; }
    if (digits == 0) return false;
    if (p.pos < p.s.size() && p.s[p.pos] == '.') {
        isInt = false; p.pos++;
        size_t frac = 0;
        while (p.pos < p.s.size() && p.s[p.pos] >= '0' && p.s[p.pos] <= '9') { p.pos++; frac++; }
        if (frac == 0) return false;
    }
    if (p.pos < p.s.size() && (p.s[p.pos] == 'e' || p.s[p.pos] == 'E')) {
        isInt = false; p.pos++;
        if (p.pos < p.s.size() && (p.s[p.pos] == '+' || p.s[p.pos] == '-')) p.pos++;
        size_t ex = 0;
        while (p.pos < p.s.size() && p.s[p.pos] >= '0' && p.s[p.pos] <= '9') { p.pos++; ex++; }
        if (ex == 0) return false;
    }
    std::string text = p.s.substr(start, p.pos - start);
    out.type = JSON_NUMBER;
    out.numberValue = std::strtod(text.c_str(), 0);
    out.isInteger = isInt && digits <= 15;
    out.intValue = out.isInteger ? std::strtoll(text.c_str(), 0, 10) : 0;
    if (std::isnan(out.numberValue) || std::isinf(out.numberValue)) return false;
    return true;
}

static bool parseArray(Parser& p, JsonValue& out, int depth) {
    out.type = JSON_ARRAY;
    p.pos++;   // [
    skipSpace(p);
    if (p.pos < p.s.size() && p.s[p.pos] == ']') { p.pos++; return true; }
    while (true) {
        JsonValue item;
        if (!parseValue(p, item, depth + 1)) return false;
        out.items.push_back(item);
        skipSpace(p);
        if (p.pos >= p.s.size()) return false;
        if (p.s[p.pos] == ',') { p.pos++; continue; }
        if (p.s[p.pos] == ']') { p.pos++; return true; }
        return false;
    }
}

static bool parseObject(Parser& p, JsonValue& out, int depth) {
    out.type = JSON_OBJECT;
    p.pos++;   // {
    skipSpace(p);
    if (p.pos < p.s.size() && p.s[p.pos] == '}') { p.pos++; return true; }
    while (true) {
        skipSpace(p);
        std::string key;
        if (!parseString(p, key)) return false;
        for (size_t i = 0; i < out.memberKeys.size(); i++) if (out.memberKeys[i] == key) return false;   // duplicate key
        skipSpace(p);
        if (p.pos >= p.s.size() || p.s[p.pos] != ':') return false;
        p.pos++;
        JsonValue value;
        if (!parseValue(p, value, depth + 1)) return false;
        out.memberKeys.push_back(key);
        out.memberValues.push_back(value);
        skipSpace(p);
        if (p.pos >= p.s.size()) return false;
        if (p.s[p.pos] == ',') { p.pos++; continue; }
        if (p.s[p.pos] == '}') { p.pos++; return true; }
        return false;
    }
}

static bool matchWord(Parser& p, const char* word) {
    size_t n = std::string(word).size();
    if (p.s.compare(p.pos, n, word) != 0) return false;
    p.pos += n;
    return true;
}

static bool parseValue(Parser& p, JsonValue& out, int depth) {
    if (depth > 8) return false;
    skipSpace(p);
    if (p.pos >= p.s.size()) return false;
    char c = p.s[p.pos];
    if (c == '{') return parseObject(p, out, depth);
    if (c == '[') return parseArray(p, out, depth);
    if (c == '"') { out.type = JSON_STRING; return parseString(p, out.stringValue); }
    if (c == 't') { out.type = JSON_BOOL; out.boolValue = true; return matchWord(p, "true"); }
    if (c == 'f') { out.type = JSON_BOOL; out.boolValue = false; return matchWord(p, "false"); }
    if (c == 'n') { out.type = JSON_NULL; return matchWord(p, "null"); }
    return parseNumber(p, out);
}

bool parseJson(const std::string& text, JsonValue& out) {
    Parser p(text);
    out = JsonValue();
    if (!parseValue(p, out, 0)) return false;
    skipSpace(p);
    return p.pos == text.size();
}

// ---------------- readers ----------------
const JsonValue* member(const JsonValue& obj, const std::string& key) {
    if (obj.type != JSON_OBJECT) return 0;
    for (size_t i = 0; i < obj.memberKeys.size(); i++) if (obj.memberKeys[i] == key) return &obj.memberValues[i];
    return 0;
}
bool has(const JsonValue& obj, const std::string& key) { return member(obj, key) != 0; }

std::string getString(const JsonValue& obj, const std::string& key, const std::string& def) {
    const JsonValue* v = member(obj, key);
    return (v && v->type == JSON_STRING) ? v->stringValue : def;
}
bool getInt(const JsonValue& obj, const std::string& key, long long& out) {
    const JsonValue* v = member(obj, key);
    if (!v || v->type != JSON_NUMBER || !v->isInteger) return false;
    out = v->intValue;
    return true;
}
long long getIntOr(const JsonValue& obj, const std::string& key, long long def) {
    long long v;
    return getInt(obj, key, v) ? v : def;
}
bool getBool(const JsonValue& obj, const std::string& key, bool def) {
    const JsonValue* v = member(obj, key);
    return (v && v->type == JSON_BOOL) ? v->boolValue : def;
}
const JsonValue* getObject(const JsonValue& obj, const std::string& key) {
    const JsonValue* v = member(obj, key);
    return (v && v->type == JSON_OBJECT) ? v : 0;
}
const JsonValue* getArray(const JsonValue& obj, const std::string& key) {
    const JsonValue* v = member(obj, key);
    return (v && v->type == JSON_ARRAY) ? v : 0;
}
bool isStringMember(const JsonValue& obj, const std::string& key) {
    const JsonValue* v = member(obj, key);
    return v && v->type == JSON_STRING;
}
bool isNullOrMissing(const JsonValue& obj, const std::string& key) {
    const JsonValue* v = member(obj, key);
    return !v || v->type == JSON_NULL;
}
