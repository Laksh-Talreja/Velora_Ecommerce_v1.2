// mail_sender.h - sends e-mail. Modes: console (prints it), smtp (curl.exe), brevo_api (curl.exe).
#ifndef VELORA_MAIL_SENDER_H
#define VELORA_MAIL_SENDER_H

#include <string>

struct MailJob { std::string to, subject, body, challengeId; };

// mode: "console", "smtp" or "brevo_api". Secrets come only from environment variables.
// Returns false (and a short reason for the console only) when sending failed.
bool sendMail(const std::string& mode, const MailJob& job, std::string& errorOut);
// For --check-config: names of the missing environment variables for a mode ("" when all is set).
std::string missingMailSettings(const std::string& mode);

#endif
