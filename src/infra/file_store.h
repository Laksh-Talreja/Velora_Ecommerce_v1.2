// file_store.h - CSV and INI files with safe saving (temp file, then replace).
#ifndef VELORA_FILE_STORE_H
#define VELORA_FILE_STORE_H

#include <map>
#include <string>
#include <vector>

typedef std::vector<std::string> CsvRow;

bool fileExists(const std::string& path);
// Reads a CSV (UTF-8, one record per line, first line = header). A damaged line is skipped and
// a warning with the file name and line number is printed. Rows hold exactly header-size columns.
bool readCsv(const std::string& path, std::vector<CsvRow>& rows, std::vector<std::string>* headerOut = 0);
// Writes header + rows to <path>.tmp, flushes, then replaces the old file. Never writes half a file.
bool writeCsvAtomic(const std::string& path, const std::vector<std::string>& header, const std::vector<CsvRow>& rows);
// Adds one line to the end of a CSV (creates it with the header when missing). Used by events and audit logs.
bool appendCsvLine(const std::string& path, const std::vector<std::string>& header, const CsvRow& fields);
// Creates the file with only its header row when it does not exist yet.
bool ensureCsv(const std::string& path, const std::vector<std::string>& header);

// key=value text files. '#' starts a comment.
bool readIni(const std::string& path, std::map<std::string, std::string>& out);
// Rewrites an INI file: replaces known keys, appends new ones, keeps comments and unknown keys.
bool writeIni(const std::string& path, const std::map<std::string, std::string>& changes);

// Shifts a timestamp column of a CSV by whole days (velora_server --refresh-demo-dates).
bool shiftTimestamps(const std::string& path, const std::string& column, int days);

// Reports leftover *.tmp files in a folder (a crash during a save). Returns how many were found.
int reportLeftoverTmp(const std::string& dir);
// Copies data/*.csv into backups/<stamp>/ and keeps only the newest 'keep' backups.
bool makeBackup(const std::string& dataDir, const std::string& backupDir, const std::string& stamp, int keep);

#endif
