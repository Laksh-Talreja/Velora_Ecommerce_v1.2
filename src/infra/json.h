// json.h - a small JSON writer and parser (no external library).
#ifndef VELORA_JSON_H
#define VELORA_JSON_H

#include <string>
#include <vector>

// Appends JSON text to a std::string and inserts commas by itself.
class JsonWriter {
public:
    JsonWriter();
    void beginObject();
    void endObject();
    void beginArray();
    void endArray();
    void key(const std::string& name);
    void str(const std::string& text);
    void num(long long n);
    void real(double d, int decimals = 1);
    void boolean(bool b);
    void nullValue();
    // Shortcuts: key + value in one call.
    void kv(const std::string& name, const std::string& text);
    void kvNum(const std::string& name, long long n);
    void kvBool(const std::string& name, bool b);
    void kvNull(const std::string& name);
    void raw(const std::string& jsonText);    // already valid JSON (used for sub-documents)
    const std::string& text() const;
private:
    void comma();
    std::string out;
    std::vector<bool> needComma;   // one flag per open object/array
    bool afterKey;
};

std::string jsonEscape(const std::string& s);

enum JsonType { JSON_NULL, JSON_BOOL, JSON_NUMBER, JSON_STRING, JSON_ARRAY, JSON_OBJECT };

struct JsonValue {
    JsonType type;
    bool boolValue;
    double numberValue;
    long long intValue;
    bool isInteger;                       // number written without a fraction or exponent
    std::string stringValue;
    std::vector<JsonValue> items;                              // array elements
    std::vector<std::string> memberKeys;                       // object keys
    std::vector<JsonValue> memberValues;                       // object values (same order)
    JsonValue() : type(JSON_NULL), boolValue(false), numberValue(0), intValue(0), isInteger(false) {}
};

// Parses text. Rejects bad syntax, nesting deeper than 8 and duplicate object keys.
bool parseJson(const std::string& text, JsonValue& out);

bool has(const JsonValue& obj, const std::string& key);
const JsonValue* member(const JsonValue& obj, const std::string& key);
std::string getString(const JsonValue& obj, const std::string& key, const std::string& def = "");
bool getInt(const JsonValue& obj, const std::string& key, long long& out);   // false if missing or not a whole number
long long getIntOr(const JsonValue& obj, const std::string& key, long long def);
bool getBool(const JsonValue& obj, const std::string& key, bool def);
const JsonValue* getObject(const JsonValue& obj, const std::string& key);
const JsonValue* getArray(const JsonValue& obj, const std::string& key);
bool isStringMember(const JsonValue& obj, const std::string& key);          // present and a JSON string
bool isNullOrMissing(const JsonValue& obj, const std::string& key);

#endif
