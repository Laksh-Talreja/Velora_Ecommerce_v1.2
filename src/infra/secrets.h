// secrets.h - loads config/secrets.ini into environment variables (real environment variables win).
#ifndef VELORA_SECRETS_H
#define VELORA_SECRETS_H
#include <string>
// Reads KEY=VALUE lines; a key already set in the environment is NOT overwritten. Returns how many were applied.
int loadSecretsFile(const std::string& path);
#endif
