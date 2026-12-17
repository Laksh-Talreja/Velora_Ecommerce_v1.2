// main.cpp - starts the Velora server and offers the admin console commands.
//   velora_server                      run the server
//   velora_server --setup-admin        create the admin account (password typed, never echoed)
//   velora_server --reset-admin        same, replaces the existing admin (server console only)
//   velora_server --check-config       check settings for presentation/production
//   velora_server --selftest           quick self tests (hashing, random, DSA)
//   velora_server --send-test-mail X   send one test e-mail to X
//   velora_server --refresh-demo-dates N   move all demo dates forward by N days
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include "app_context.h"
#include "api/api_common.h"
#include "infra/file_store.h"
#include "infra/mail_sender.h"
#include "infra/secrets.h"
#include "infra/crypto.h"
#include "infra/security.h"
#include "infra/utils.h"
#include "managers/auth_manager.h"
#include "managers/inventory_manager.h"
#include "managers/order_manager.h"
#include "managers/storage.h"
#include "managers/tracker.h"
#ifdef _WIN32
#include <conio.h>
#else
#include <termios.h>
#include <unistd.h>
#endif

namespace fs = std::filesystem;

// Finds the project folder: the current folder if it has config/, else the folder above the program.
static std::string findRoot(const char* argv0) {
    std::error_code ec;
    if (fs::exists("config", ec)) return fs::current_path(ec).string();
    fs::path exe = fs::absolute(argv0, ec).parent_path();
    if (fs::exists(exe / "config", ec)) return exe.string();
    if (fs::exists(exe.parent_path() / "config", ec)) return exe.parent_path().string();
    return fs::current_path(ec).string();
}

// Reads a line without showing it (passwords).
static std::string readHidden(const std::string& prompt) {
    std::cout << prompt << std::flush;
    std::string s;
#ifdef _WIN32
    int c;
    while ((c = _getch()) != '\r' && c != '\n') { if (c == 8) { if (!s.empty()) s.erase(s.size() - 1); } else s += (char)c; }
#else
    termios oldt, newt;
    bool tty = isatty(0) && tcgetattr(0, &oldt) == 0;
    if (tty) { newt = oldt; newt.c_lflag &= ~(tcflag_t)ECHO; tcsetattr(0, TCSANOW, &newt); }
    std::getline(std::cin, s);
    if (tty) tcsetattr(0, TCSANOW, &oldt);
#endif
    std::cout << "\n";
    return s;
}

static std::string readLine(const std::string& prompt) { std::cout << prompt << std::flush; std::string s; std::getline(std::cin, s); return trim(s); }

// Loads settings and data into the context; returns false with a message on failure.
static bool loadApp(AppContext& app, const char* argv0, bool needData) {
    app.rootDir = findRoot(argv0);
    app.dataDir = app.rootDir + "/data"; app.configDir = app.rootDir + "/config";
    app.frontendDir = app.rootDir + "/frontend"; app.backupDir = app.rootDir + "/backups";
    std::error_code ec;
    fs::create_directories(app.dataDir, ec); fs::create_directories(app.configDir, ec); fs::create_directories(app.backupDir, ec);
    loadSecretsFile(app.configDir + "/secrets.ini");          // VELORA_* values; real environment variables win
    std::string err;
    if (!loadSettings(app, err)) { std::cerr << "Settings error: " << err << "\n"; return false; }
    if (!needData) { ensureDataFiles(app); return true; }
    if (!loadAllData(app, err)) { std::cerr << "Data error: " << err << "\n"; return false; }
    return true;
}

// Creates or replaces the admin account from console input.
static int setupAdmin(AppContext& app, bool reset) {
    if (!app.admins.empty() && !reset) { std::cout << "An admin account already exists. Use --reset-admin to replace it.\n"; return 1; }
    std::string user = readLine("Admin username (4-20 letters, digits . _ -): "), name = readLine("Display name [Store Owner]: ");
    std::string email = readLine("Admin email (login codes and password recovery are sent here): ");
    if (!isValidEmail(email)) { std::cout << "A valid admin email is required.\n"; return 1; }
    const char* envPw = std::getenv("VELORA_ADMIN_PASSWORD");        // optional, for scripted setup only
    std::string pw = envPw ? envPw : readHidden("Password (8-64, letter + digit): ");
    if (!envPw && readHidden("Repeat password: ") != pw) { std::cout << "Passwords do not match.\n"; return 1; }
    Status s = createAdminAccount(app, user, name, email, pw);
    if (!s.ok) { std::cout << "Could not create the admin: " << s.message << "\n"; return 1; }
    std::cout << "Admin account saved. You can now log in at /admin/login.html\n";
    return 0;
}

// Production-style checks of the settings.
static int checkConfig(AppContext& app) {
    int problems = 0;
    std::cout << "app_mode=" << app.cfg.appMode << " mail_mode=" << app.cfg.mailMode << " port=" << app.cfg.port << "\n";
    if (app.cfg.appMode != "development") {
        if (app.cfg.mailMode == "console") { std::cout << "PROBLEM: mail_mode=console cannot be used outside development.\n"; problems++; }
        if (!app.cfg.adminLoginOtp) { std::cout << "PROBLEM: admin_login_otp must be true.\n"; problems++; }
        if (!app.cfg.adminAccountOtp) { std::cout << "PROBLEM: admin_account_otp must be true.\n"; problems++; }
    }
    std::string miss = missingMailSettings(app.cfg.mailMode);
    if (!miss.empty()) { std::cout << "PROBLEM: mail settings missing: " << miss << "\n"; problems++; }
    for (size_t i = 0; i < app.admins.size(); i++) if (app.admins[i].email.empty()) { std::cout << "PROBLEM: admin '" << app.admins[i].username << "' has no email; admin login codes cannot be sent. Run --reset-admin.\n"; problems++; }
    if (app.cfg.mailMode == "console") std::cout << "NOTE: mail_mode=console only prints codes in this window; real customers will not receive them.\n";
    if (app.admins.empty()) { std::cout << "NOTE: no admin account yet (run --setup-admin).\n"; }
    std::cout << (problems ? "Config has problems.\n" : "Config OK.\n");
    return problems ? 1 : 0;
}

static int check(bool ok, const char* what) { std::cout << (ok ? "  ok   " : "  FAIL ") << what << "\n"; return ok ? 0 : 1; }

// Quick self tests of the security helpers.
static int selfTest() {
    int bad = 0;
    std::cout << "Velora self test\n";
    bad += check(sha256Hex("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", "SHA-256 known answer");
    std::string h = hashPassword("Secret123", 100000);
    bad += check(!h.empty() && verifyPassword(h, "Secret123") && !verifyPassword(h, "Secret124"), "PBKDF2 hash and verify");
    bad += check(randomHex(32).size() == 32 && randomHex(32) != randomHex(32), "random tokens differ");
    { unsigned char k[16], in[16], out[16]; size_t n = 0;
      hexToBytes("000102030405060708090a0b0c0d0e0f", k, 16, n); hexToBytes("00112233445566778899aabbccddeeff", in, 16, n);
      aes128EncryptBlock(k, in, out);
      bad += check(bytesToHex(out, 16) == "69c4e0d86a7b0430d8cdb78070b4c55a", "AES-128 FIPS-197 known answer"); }
    bad += check(base64Encode("Man") == "TWFu" && base64Encode("Ma") == "TWE=" && base64Encode("M") == "TQ==", "Base64 known answers");
    bad += check(isValidEmail("a@b.co") && !isValidEmail("a@b"), "e-mail validation");
    std::cout << (bad ? "SELF TEST FAILED\n" : "All self tests passed.\n");
    return bad ? 1 : 0;
}

// Moves the dates of the demo data forward by whole days.
static int refreshDates(AppContext& app, int days) {
    const char* spec[][2] = { {"orders.csv", "createdAt"}, {"order_history.csv", "at"}, {"events.csv", "at"}, {"reviews.csv", "createdAt"},
                              {"messages.csv", "createdAt"}, {"inventory_log.csv", "at"}, {"customers.csv", "createdAt"} };
    for (size_t i = 0; i < sizeof(spec) / sizeof(spec[0]); i++) {
        bool ok = shiftTimestamps(app.dataDir + "/" + spec[i][0], spec[i][1], days);
        std::cout << (ok ? "shifted " : "skipped ") << spec[i][0] << "\n";
    }
    return 0;
}

static int sendTestMail(AppContext& app, const std::string& to) {
    MailJob j; j.to = to; j.subject = "Velora test email"; j.body = "If you can read this, Velora email sending works.";
    std::string err;
    if (!sendMail(app.cfg.mailMode, j, err)) { std::cout << "Sending failed: " << err << "\n"; return 1; }
    std::cout << "Test mail sent (mode " << app.cfg.mailMode << ").\n";
    return 0;
}

// Startup: indexes, counters, queue, stock repair, backup.
static void prepareApp(AppContext& app) {
    int fixed = repairStockFromLog(app);
    if (fixed > 0) std::cout << "Startup check: repaired stock of " << fixed << " variant(s) from the inventory log.\n";
    rebuildIndexes(app); rebuildCounters(app); buildOrderQueue(app);
    app.dummyHash = hashPassword("dummy-password-1", (unsigned int)app.cfg.pbkdf2Iterations);
    app.lastBackup = nowEpoch();
    makeBackup(app.dataDir, app.backupDir, "startup_" + std::to_string(app.lastBackup), app.cfg.backupKeep);
}

int main(int argc, char** argv) {
    std::string cmd = argc > 1 ? argv[1] : "";
    if (cmd == "--selftest") return selfTest();
    AppContext app;
    app.lastBackup = 0;
    bool consoleCmd = !cmd.empty();
    if (!loadApp(app, argv[0], !consoleCmd || cmd == "--setup-admin" || cmd == "--reset-admin" || cmd == "--refresh-demo-dates" || cmd == "--check-config")) return 1;
    if (cmd == "--setup-admin") return setupAdmin(app, false);
    if (cmd == "--reset-admin") return setupAdmin(app, true);
    if (cmd == "--check-config") return checkConfig(app);
    if (cmd == "--send-test-mail") return argc > 2 ? sendTestMail(app, argv[2]) : (std::cout << "Usage: --send-test-mail you@example.com\n", 1);
    if (cmd == "--refresh-demo-dates") return refreshDates(app, argc > 2 ? std::atoi(argv[2]) : 0);
    if (consoleCmd) { std::cout << "Unknown command " << cmd << "\n"; return 1; }
    prepareApp(app);
    Router router; registerRoutes(router);
    HttpServer server(app, router);
    server.onMailFailed = mailFailedHook; server.onTick = tickHook; server.onBigBodyGate = uploadGate;
    std::string err;
    if (!server.start(err)) { std::cerr << "Cannot start: " << err << "\n"; return 1; }
    std::cout << "Velora is running at http://" << (app.cfg.bindAddress == "0.0.0.0" ? "localhost" : app.cfg.bindAddress) << ":" << app.cfg.port << "/  (mode " << app.cfg.appMode << ")\n";
    if (app.admins.empty()) std::cout << "No admin account yet. Stop the server and run: velora_server --setup-admin\n";
    { std::string miss = missingMailSettings(app.cfg.mailMode);
      if (!miss.empty()) std::cout << "WARNING: e-mail is not configured (missing " << miss << "). Registration, password reset and admin login codes cannot be delivered until you fill config/secrets.ini (see README).\n";
      else if (app.cfg.mailMode == "console") std::cout << "NOTE: mail_mode=console - e-mails (including codes) are printed in this window only.\n"; }
    server.run();
    return 0;
}
