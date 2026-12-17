// auth_manager.h - sessions (tokens), e-mail codes (OTP challenges), account lookups and the audit log.
#ifndef VELORA_AUTH_MANAGER_H
#define VELORA_AUTH_MANAGER_H

#include "product_manager.h"

const int CUSTOMER_SESSION_SECONDS = 7 * 24 * 3600;
const int ADMIN_SESSION_SECONDS = 2 * 3600;
const int ADMIN_IDLE_SECONDS = 15 * 60;
const int OTP_VALID_SECONDS = 300;
const int OTP_RESEND_SECONDS = 30;

// ---- sessions: only SHA-256(token) is stored ----
std::string createSession(AppContext& app, const std::string& ownerId, bool isAdmin, long long& expiresAt);
const Session* findSession(AppContext& app, const std::string& token, bool isAdmin, long long now);   // checks expiry and idle time
void endSession(AppContext& app, const std::string& token);
void endSessionsOf(AppContext& app, const std::string& ownerId, bool isAdmin, const std::string& exceptToken);
void sweepExpired(AppContext& app, long long now);

// ---- lookups ----
Customer* findCustomerByEmail(AppContext& app, const std::string& email);
Customer* findCustomerById(AppContext& app, const std::string& id);
AdminAccount* findAdminByName(AppContext& app, const std::string& username);
AdminAccount* findAdminById(AppContext& app, const std::string& id);
void writeAccount(const Customer& c, JsonWriter& w);       // {id,name,email,phone}

// ---- OTP challenges ----
// 'proto' carries purpose, email, ownerId and any pending data. The e-mail is queued in 'mail'.
Status newChallenge(AppContext& app, const std::string& ip, Challenge proto, std::vector<MailJob>& mail, std::string& json);
Status resendChallenge(AppContext& app, const std::string& id, bool isAdmin, const std::string& ip, std::vector<MailJob>& mail, std::string& json);
// Checks the code. On success the challenge is consumed (single use) and returned in 'out'.
Status checkCode(AppContext& app, const std::string& id, const std::string& code, bool isAdmin, const std::string& purpose1, const std::string& purpose2, Challenge& out);
void discardChallenge(AppContext& app, const std::string& id);
std::string fakeChallengeJson(AppContext& app);            // same shape as a real forgot answer (no account behind it)
std::string forgotJson(const std::string& challengeId);

// ---- passwords ----
Status checkPasswordRules(const std::string& password, const std::string& field);
MailJob makeNoticeMail(const std::string& to, const std::string& subject, const std::string& text);

// ---- accounts ----
Status createAdminAccount(AppContext& app, const std::string& username, const std::string& displayName, const std::string& email, const std::string& password);
bool setAdminPassword(AppContext& app, const std::string& username, const std::string& password);

// ---- audit log (never stores passwords, codes or tokens) ----
void auditLog(AppContext& app, const std::string& actor, const std::string& type, const std::string& target, const std::string& summary, const std::string& ip, bool ok);

#endif
