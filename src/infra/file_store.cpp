// file_store.cpp - CSV / INI reading and atomic writing.
#include "file_store.h"
#include "utils.h"
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <algorithm>

#ifdef _WIN32
#include <windows.h>
#endif

namespace fs = std::filesystem;

bool fileExists(const std::string& path) {
    std::error_code ec;
    return fs::exists(fs::path(path), ec);
}

// Text rules: backslash -> \\ and newline -> \n so one record is always one line.
static std::string escapeText(const std::string& s) {
    std::string out;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '\\') out += "\\\\";
        else if (s[i] == '\n') out += "\\n";
        else if (s[i] == '\r') continue;
        else out += s[i];
    }
    return out;
}

static std::string unescapeText(const std::string& s) {
    std::string out;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '\\' && i + 1 < s.size()) {
            if (s[i + 1] == 'n') { out += '\n'; i++; continue; }
            if (s[i + 1] == '\\') { out += '\\'; i++; continue; }
        }
        out += s[i];
    }
    return out;
}

// Quotes a field when it holds a comma, a double quote or a leading/trailing space.
static std::string quoteField(const std::string& raw) {
    std::string s = escapeText(raw);
    bool need = s.find(',') != std::string::npos || s.find('"') != std::string::npos || (!s.empty() && (s[0] == ' ' || s[s.size() - 1] == ' '));
    if (!need) return s;
    std::string out = "\"";
    for (size_t i = 0; i < s.size(); i++) { if (s[i] == '"') out += "\"\""; else out += s[i]; }
    return out + "\"";
}

static std::string joinRow(const CsvRow& row) {
    std::string line;
    for (size_t i = 0; i < row.size(); i++) { if (i) line += ','; line += quoteField(row[i]); }
    return line;
}

// Splits one CSV line into fields (quotes, doubled quotes). False when a quote is left open.
static bool parseLine(const std::string& line, CsvRow& fields) {
    fields.clear();
    std::string cur;
    bool quoted = false;
    for (size_t i = 0; i < line.size(); i++) {
        char c = line[i];
        if (quoted) {
            if (c == '"') { if (i + 1 < line.size() && line[i + 1] == '"') { cur += '"'; i++; } else quoted = false; }
            else cur += c;
        } else if (c == '"' && cur.empty()) quoted = true;
        else if (c == ',') { fields.push_back(unescapeText(cur)); cur.clear(); }
        else cur += c;
    }
    if (quoted) return false;
    fields.push_back(unescapeText(cur));
    return true;
}

bool readCsv(const std::string& path, std::vector<CsvRow>& rows, std::vector<std::string>* headerOut) {
    rows.clear();
    std::ifstream in(path.c_str(), std::ios::binary);
    if (!in) return false;
    std::string line;
    int lineNo = 0;
    size_t columns = 0;
    while (std::getline(in, line)) {
        lineNo++;
        if (!line.empty() && line[line.size() - 1] == '\r') line.erase(line.size() - 1);
        if (lineNo == 1 && line.size() >= 3 && (unsigned char)line[0] == 0xEF) line.erase(0, 3);   // UTF-8 BOM
        if (line.empty()) continue;
        CsvRow fields;
        if (!parseLine(line, fields)) { std::printf("WARNING: %s line %d is damaged and was skipped.\n", path.c_str(), lineNo); continue; }
        if (columns == 0) { columns = fields.size(); if (headerOut) *headerOut = fields; continue; }
        if (fields.size() != columns) { std::printf("WARNING: %s line %d has %d columns, expected %d. Skipped.\n", path.c_str(), lineNo, (int)fields.size(), (int)columns); continue; }
        rows.push_back(fields);
    }
    return true;
}

#ifdef _WIN32
// Windows: replace the old file with the new one in one step.
static bool replaceFile(const std::string& tmp, const std::string& path) {
    return MoveFileExA(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
}
#else
static bool replaceFile(const std::string& tmp, const std::string& path) { return std::rename(tmp.c_str(), path.c_str()) == 0; }
#endif

// Writes the text to <path>.tmp and then replaces the old file.
static bool writeTextAtomic(const std::string& path, const std::string& text) {
    std::string tmp = path + ".tmp";
    {
        std::ofstream out(tmp.c_str(), std::ios::binary | std::ios::trunc);
        if (!out) return false;
        out << text;
        out.flush();
        if (!out) return false;
    }
    if (!replaceFile(tmp, path)) { std::remove(tmp.c_str()); return false; }
    return true;
}

bool writeCsvAtomic(const std::string& path, const std::vector<std::string>& header, const std::vector<CsvRow>& rows) {
    std::string text = joinRow(header) + "\n";
    for (size_t i = 0; i < rows.size(); i++) text += joinRow(rows[i]) + "\n";
    return writeTextAtomic(path, text);
}

bool ensureCsv(const std::string& path, const std::vector<std::string>& header) {
    if (fileExists(path)) return true;
    return writeCsvAtomic(path, header, std::vector<CsvRow>());
}

bool appendCsvLine(const std::string& path, const std::vector<std::string>& header, const CsvRow& fields) {
    if (!ensureCsv(path, header)) return false;
    std::ofstream out(path.c_str(), std::ios::binary | std::ios::app);
    if (!out) return false;
    out << joinRow(fields) << "\n";
    out.flush();
    return (bool)out;
}

bool readIni(const std::string& path, std::map<std::string, std::string>& out) {
    std::ifstream in(path.c_str(), std::ios::binary);
    if (!in) return false;
    std::string line;
    while (std::getline(in, line)) {
        line = trim(line);
        if (line.empty() || line[0] == '#') continue;
        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        out[trim(line.substr(0, eq))] = unescapeText(trim(line.substr(eq + 1)));
    }
    return true;
}

bool writeIni(const std::string& path, const std::map<std::string, std::string>& changes) {
    std::ifstream in(path.c_str(), std::ios::binary);
    std::string text, line;
    std::map<std::string, bool> written;
    while (in && std::getline(in, line)) {
        std::string t = trim(line);
        size_t eq = t.find('=');
        if (!t.empty() && t[0] != '#' && eq != std::string::npos) {
            std::string key = trim(t.substr(0, eq));
            std::map<std::string, std::string>::const_iterator it = changes.find(key);
            if (it != changes.end()) { text += key + "=" + escapeText(it->second) + "\n"; written[key] = true; continue; }
        }
        text += line + "\n";
    }
    for (std::map<std::string, std::string>::const_iterator it = changes.begin(); it != changes.end(); ++it)
        if (!written[it->first]) text += it->first + "=" + escapeText(it->second) + "\n";
    return writeTextAtomic(path, text);
}

// Adds 'days' to the ISO timestamp in one column of a CSV.
bool shiftTimestamps(const std::string& path, const std::string& column, int days) {
    std::vector<CsvRow> rows; std::vector<std::string> header;
    if (!readCsv(path, rows, &header)) return false;
    size_t col = header.size();
    for (size_t i = 0; i < header.size(); i++) if (header[i] == column) col = i;
    if (col == header.size()) return true;   // this file has no such column
    for (size_t r = 0; r < rows.size(); r++) {
        long long e;
        if (isoToEpoch(rows[r][col], e)) rows[r][col] = epochToIso(e + (long long)days * 86400);
    }
    return writeCsvAtomic(path, header, rows);
}

int reportLeftoverTmp(const std::string& dir) {
    int found = 0;
    std::error_code ec;
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        std::string name = it->path().filename().string();
        if (name.size() > 4 && name.compare(name.size() - 4, 4, ".tmp") == 0) {
            std::printf("WARNING: leftover temporary file %s (a save was interrupted). The old file is kept.\n", name.c_str());
            found++;
        }
    }
    return found;
}

bool makeBackup(const std::string& dataDir, const std::string& backupDir, const std::string& stamp, int keep) {
    std::error_code ec;
    fs::create_directories(backupDir + "/" + stamp, ec);
    if (ec) return false;
    for (fs::directory_iterator it(dataDir, ec), end; !ec && it != end; it.increment(ec)) {
        std::string ext = it->path().extension().string();
        if (ext == ".csv" || ext == ".ini") fs::copy_file(it->path(), fs::path(backupDir + "/" + stamp + "/" + it->path().filename().string()), fs::copy_options::overwrite_existing, ec);
    }
    std::vector<std::string> names;
    for (fs::directory_iterator it(backupDir, ec), end; !ec && it != end; it.increment(ec))
        if (it->is_directory()) names.push_back(it->path().filename().string());
    std::sort(names.begin(), names.end());     // timestamps sort oldest first
    while ((int)names.size() > keep) { fs::remove_all(fs::path(backupDir + "/" + names[0]), ec); names.erase(names.begin()); }
    return true;
}
