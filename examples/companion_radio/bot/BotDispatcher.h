#pragma once

#include "BotCommandRegistry.h"
#include "BotConfig.h"

#include <stddef.h>
#include <stdint.h>

class BotDispatcher {
public:
  static const int MAX_COOLDOWN_ENTRIES = 32;

  explicit BotDispatcher(BotConfig& config);

  bool registerCommand(BotCommand* command);
  bool loadConfiguration();
  bool handleIncoming(const BotRequestContext& request, uint32_t now_millis,
                      char* reply, size_t reply_size,
                      char* matched_command_id, size_t matched_command_id_size);
  bool handleCliCommand(const char* command, char* reply);
  void recordCooldown(uint64_t requester_key, const char* command_id, uint32_t now_millis);

private:
  struct CooldownEntry {
    uint64_t requester_key;
    uint32_t command_key;
    uint32_t last_millis;
    bool used;
  };

  BotConfig& _config;
  BotCommandRegistry _registry;
  CooldownEntry _cooldowns[MAX_COOLDOWN_ENTRIES];

  bool isCoolingDown(uint64_t requester_key, uint32_t command_key, uint32_t now_millis) const;
  void recordCooldownEntry(uint64_t requester_key, uint32_t command_key, uint32_t now_millis);
  void pruneUnknownCommands();
  bool keywordInUse(const char* command_id, const char* keyword) const;
  static uint32_t commandKey(const char* id);
};
