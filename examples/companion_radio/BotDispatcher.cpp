#include "bot/BotDispatcher.h"

#include "bot/commands/PingCommand.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace {

bool asciiEqualIgnoreCaseN(const char* left, const char* right, size_t length) {
  for (size_t i = 0; i < length; i++) {
    if (left[i] == 0 || tolower((unsigned char) left[i]) != tolower((unsigned char) right[i])) {
      return false;
    }
  }
  return true;
}

bool keywordsEqual(const char* left, const char* right) {
  size_t left_length = strlen(left);
  size_t right_length = strlen(right);
  return left_length == right_length && asciiEqualIgnoreCaseN(left, right, left_length);
}

bool containsWord(const char* text, const char* word) {
  if (!text || !word || !*word) {
    return false;
  }

  size_t word_length = strlen(word);
  for (const char* p = text; *p; p++) {
    if (strlen(p) < word_length) {
      break;
    }
    bool left_boundary = (p == text) || isspace((unsigned char) *(p - 1));
    const char* after = p + word_length;
    bool right_boundary = (*after == 0) || isspace((unsigned char) *after);
    if (left_boundary && right_boundary &&
        asciiEqualIgnoreCaseN(p, word, word_length)) {
      return true;
    }
  }
  return false;
}

bool containsMention(const char* text, const char* mention_name) {
  if (!text || !mention_name || !*mention_name) {
    return false;
  }

  char pattern[64];
  int written = snprintf(pattern, sizeof(pattern), "@[%s]", mention_name);
  if (written < 0 || (size_t) written >= sizeof(pattern)) {
    return false;
  }

  size_t pattern_length = written;
  for (const char* p = text; *p; p++) {
    if (strlen(p) >= pattern_length &&
        asciiEqualIgnoreCaseN(p, pattern, pattern_length)) {
      return true;
    }
  }
  return false;
}

bool parseBool(const char* value, bool* result) {
  if (!value || !result) {
    return false;
  }
  if (strcmp(value, "1") == 0 || strcmp(value, "true") == 0 || strcmp(value, "on") == 0) {
    *result = true;
    return true;
  }
  if (strcmp(value, "0") == 0 || strcmp(value, "false") == 0 || strcmp(value, "off") == 0) {
    *result = false;
    return true;
  }
  return false;
}

bool parseUInt32(const char* value, uint32_t* result) {
  if (!value || !result || !*value) {
    return false;
  }
  char* end = NULL;
  unsigned long parsed = strtoul(value, &end, 10);
  if (!end || *end != 0 || parsed > 0xFFFFFFFFUL) {
    return false;
  }
  *result = (uint32_t) parsed;
  return true;
}

bool exactCommand(const char* command, const char* expected) {
  return command && expected && strcmp(command, expected) == 0;
}

bool startsWith(const char* text, const char* prefix) {
  return text && prefix && strncmp(text, prefix, strlen(prefix)) == 0;
}

}  // namespace

BotDispatcher::BotDispatcher(BotConfig& config)
    : _config(config) {
  memset(_cooldowns, 0, sizeof(_cooldowns));
  static PingCommand ping_command;
  registerCommand(&ping_command);
}

bool BotDispatcher::registerCommand(BotCommand* command) {
  return _registry.registerCommand(command);
}

bool BotDispatcher::loadConfiguration() {
  bool loaded = _config.load();
  pruneUnknownCommands();
  return loaded;
}

bool BotDispatcher::handleIncoming(const BotRequestContext& request, uint32_t now_millis,
                                   char* reply, size_t reply_size,
                                   char* matched_command_id, size_t matched_command_id_size) {
  if (!_config.enabled() || !request.message || !reply || reply_size == 0 ||
      !matched_command_id || matched_command_id_size == 0) {
    return false;
  }
  reply[0] = 0;
  matched_command_id[0] = 0;
  if (request.is_self && _config.ignoreSelf()) {
    return false;
  }
  if (request.is_channel && !_config.channelAllowed(request.channel_name)) {
    return false;
  }
  // Mention is only required in channels. A DM addresses the bot directly, so
  // there is no mention - the keyword alone is enough.
  if (_config.requireMention() && request.is_channel &&
      !containsMention(request.message, request.mention_name)) {
    return false;
  }

  for (int i = 0; i < _registry.size(); i++) {
    BotCommand* command = _registry.at(i);
    if (!_config.commandEnabled(command->id(), command->defaultEnabled())) {
      continue;
    }

    char keyword[BotConfig::MAX_COMMAND_KEYWORD_LENGTH + 1];
    if (!_config.commandKeyword(command->id(), command->defaultKeyword(),
                                keyword, sizeof(keyword))) {
      continue;
    }
    if (!containsWord(request.message, keyword)) {
      continue;
    }

    uint32_t command_key = commandKey(command->id());
    if (isCoolingDown(request.requester_key, command_key, now_millis)) {
      continue;
    }

    size_t max_length = request.max_reply_length;
    if (max_length == 0 || max_length > reply_size) {
      max_length = reply_size;
    }
    size_t written = command->handle(request, reply, max_length);
    if (written == 0 || written >= max_length) {
      reply[0] = 0;
      continue;
    }
    reply[written] = 0;

    strncpy(matched_command_id, command->id(), matched_command_id_size - 1);
    matched_command_id[matched_command_id_size - 1] = 0;
    return true;
  }
  return false;
}

bool BotDispatcher::handleCliCommand(const char* command, char* reply) {
  if (!command || !reply) {
    return false;
  }

  if (exactCommand(command, "get bot.enabled")) {
    snprintf(reply, 32, "> %d", _config.enabled() ? 1 : 0);
    return true;
  }
  if (startsWith(command, "set bot.enabled ")) {
    bool enabled = false;
    if (!parseBool(command + strlen("set bot.enabled "), &enabled)) {
      strcpy(reply, "Error, expected 0 or 1");
      return true;
    }
    if (!_config.setEnabled(enabled)) {
      strcpy(reply, "Error, could not save configuration");
      return true;
    }
    strcpy(reply, "OK");
    return true;
  }

  if (exactCommand(command, "get bot.require_mention")) {
    snprintf(reply, 32, "> %d", _config.requireMention() ? 1 : 0);
    return true;
  }
  if (startsWith(command, "set bot.require_mention ")) {
    bool required = false;
    if (!parseBool(command + strlen("set bot.require_mention "), &required)) {
      strcpy(reply, "Error, expected 0 or 1");
      return true;
    }
    if (!_config.setRequireMention(required)) {
      strcpy(reply, "Error, could not save configuration");
      return true;
    }
    strcpy(reply, "OK");
    return true;
  }

  if (exactCommand(command, "get bot.ignore_self")) {
    snprintf(reply, 32, "> %d", _config.ignoreSelf() ? 1 : 0);
    return true;
  }
  if (startsWith(command, "set bot.ignore_self ")) {
    bool ignore = false;
    if (!parseBool(command + strlen("set bot.ignore_self "), &ignore)) {
      strcpy(reply, "Error, expected 0 or 1");
      return true;
    }
    if (!_config.setIgnoreSelf(ignore)) {
      strcpy(reply, "Error, could not save configuration");
      return true;
    }
    strcpy(reply, "OK");
    return true;
  }

  if (exactCommand(command, "get bot.use_emoji")) {
    snprintf(reply, 32, "> %d", _config.useEmoji() ? 1 : 0);
    return true;
  }
  if (startsWith(command, "set bot.use_emoji ")) {
    bool enabled = false;
    if (!parseBool(command + strlen("set bot.use_emoji "), &enabled)) {
      strcpy(reply, "Error, expected 0 or 1");
      return true;
    }
    if (!_config.setUseEmoji(enabled)) {
      strcpy(reply, "Error, could not save configuration");
      return true;
    }
    strcpy(reply, "OK");
    return true;
  }

  if (exactCommand(command, "get bot.cooldown")) {
    snprintf(reply, 32, "> %lu", (unsigned long) _config.cooldownSeconds());
    return true;
  }
  if (startsWith(command, "set bot.cooldown ")) {
    uint32_t seconds = 0;
    if (!parseUInt32(command + strlen("set bot.cooldown "), &seconds) ||
        seconds > BotConfig::MAX_COOLDOWN_SECONDS) {
      snprintf(reply, 64, "Error, expected 0-%lu", (unsigned long) BotConfig::MAX_COOLDOWN_SECONDS);
      return true;
    }
    if (!_config.setCooldownSeconds(seconds)) {
      strcpy(reply, "Error, could not save configuration");
      return true;
    }
    strcpy(reply, "OK");
    return true;
  }

  if (exactCommand(command, "get bot.location")) {
    snprintf(reply, 64, "> %s", _config.location());
    return true;
  }
  if (startsWith(command, "set bot.location ")) {
    const char* location = command + strlen("set bot.location ");
    if (!BotConfig::validLocation(location)) {
      strcpy(reply, "Error, invalid location");
      return true;
    }
    if (!_config.setLocation(location)) {
      strcpy(reply, "Error, could not save configuration");
      return true;
    }
    strcpy(reply, "OK");
    return true;
  }

  if (exactCommand(command, "get bot.channels")) {
    snprintf(reply, 80, "> %s", _config.channels());
    return true;
  }
  if (startsWith(command, "set bot.channels ")) {
    const char* channels = command + strlen("set bot.channels ");
    char normalized[BotConfig::MAX_CHANNEL_ALLOWLIST_LENGTH + 1];
    if (!BotConfig::normalizeChannels(channels, normalized, sizeof(normalized))) {
      strcpy(reply, "Error, invalid channel list");
      return true;
    }
    if (!_config.setChannels(channels)) {
      strcpy(reply, "Error, could not save configuration");
      return true;
    }
    strcpy(reply, "OK");
    return true;
  }

  if (exactCommand(command, "get bot.commands")) {
    size_t used = 0;
    int written = snprintf(reply, 160, "> ");
    used = written > 0 ? written : 0;
    for (int i = 0; i < _registry.size() && used < 150; i++) {
      BotCommand* bot_command = _registry.at(i);
      char keyword[BotConfig::MAX_COMMAND_KEYWORD_LENGTH + 1];
      if (!_config.commandKeyword(bot_command->id(), bot_command->defaultKeyword(),
                                  keyword, sizeof(keyword))) {
        strcpy(reply, "Error, invalid command configuration");
        return true;
      }
      bool enabled = _config.commandEnabled(bot_command->id(), bot_command->defaultEnabled());
      written = snprintf(reply + used, 160 - used, "%s%s=%s=%d",
                         i ? "," : "", bot_command->id(), keyword, enabled ? 1 : 0);
      if (written < 0 || (size_t) written >= 160 - used) {
        break;
      }
      used += written;
    }
    return true;
  }

  const char* get_prefix = "get bot.command.";
  const char* set_prefix = "set bot.command.";
  if (startsWith(command, get_prefix)) {
    const char* id = command + strlen(get_prefix);
    const char* keyword_suffix = strstr(id, ".keyword");
    const char* enabled_suffix = strstr(id, ".enabled");
    if ((keyword_suffix && keyword_suffix[strlen(".keyword")] == 0) ||
        (enabled_suffix && enabled_suffix[strlen(".enabled")] == 0)) {
      char command_id[BotConfig::MAX_COMMAND_ID_LENGTH + 1];
      size_t id_length = keyword_suffix
          ? (size_t) (keyword_suffix - id) : (size_t) (enabled_suffix - id);
      if (id_length == 0 || id_length > BotConfig::MAX_COMMAND_ID_LENGTH) {
        strcpy(reply, "Error, invalid command id");
        return true;
      }
      memcpy(command_id, id, id_length);
      command_id[id_length] = 0;

      BotCommand* bot_command = _registry.findById(command_id);
      if (!bot_command) {
        strcpy(reply, "Error, unknown command");
        return true;
      }

      if (keyword_suffix) {
        char keyword[BotConfig::MAX_COMMAND_KEYWORD_LENGTH + 1];
        _config.commandKeyword(command_id, bot_command->defaultKeyword(), keyword, sizeof(keyword));
        snprintf(reply, 64, "> %s", keyword);
      } else {
        bool enabled = _config.commandEnabled(command_id, bot_command->defaultEnabled());
        snprintf(reply, 32, "> %d", enabled ? 1 : 0);
      }
      return true;
    }
  }

  if (startsWith(command, set_prefix)) {
    const char* id = command + strlen(set_prefix);
    const char* keyword_marker = strstr(id, ".keyword ");
    const char* enabled_marker = strstr(id, ".enabled ");
    if (keyword_marker || enabled_marker) {
      const char* marker = keyword_marker ? keyword_marker : enabled_marker;
      size_t id_length = marker - id;
      if (id_length == 0 || id_length > BotConfig::MAX_COMMAND_ID_LENGTH) {
        strcpy(reply, "Error, invalid command id");
        return true;
      }
      char command_id[BotConfig::MAX_COMMAND_ID_LENGTH + 1];
      memcpy(command_id, id, id_length);
      command_id[id_length] = 0;

      BotCommand* bot_command = _registry.findById(command_id);
      if (!bot_command) {
        strcpy(reply, "Error, unknown command");
        return true;
      }

      const char* value = marker + (keyword_marker ? strlen(".keyword ") : strlen(".enabled "));
      if (keyword_marker) {
        if (!BotConfig::validCommandKeyword(value)) {
          strcpy(reply, "Error, invalid keyword");
          return true;
        }
        if (keywordInUse(command_id, value)) {
          strcpy(reply, "Error, keyword already in use");
          return true;
        }
        if (!_config.setCommandKeyword(command_id, value)) {
          strcpy(reply, "Error, could not save configuration");
          return true;
        }
      } else {
        bool enabled = false;
        if (!parseBool(value, &enabled)) {
          strcpy(reply, "Error, expected 0 or 1");
          return true;
        }
        if (!_config.setCommandEnabled(command_id, enabled)) {
          strcpy(reply, "Error, could not save configuration");
          return true;
        }
      }
      strcpy(reply, "OK");
      return true;
    }
  }

  return false;
}

bool BotDispatcher::isCoolingDown(uint64_t requester_key, uint32_t command_key,
                                  uint32_t now_millis) const {
  uint32_t cooldown_millis = _config.cooldownSeconds() * 1000UL;
  if (cooldown_millis == 0) {
    return false;
  }

  for (int i = 0; i < MAX_COOLDOWN_ENTRIES; i++) {
    const CooldownEntry& entry = _cooldowns[i];
    if (entry.used && entry.requester_key == requester_key && entry.command_key == command_key) {
      return (uint32_t) (now_millis - entry.last_millis) < cooldown_millis;
    }
  }
  return false;
}

void BotDispatcher::recordCooldown(uint64_t requester_key, const char* command_id,
                                   uint32_t now_millis) {
  if (!command_id) {
    return;
  }
  recordCooldownEntry(requester_key, commandKey(command_id), now_millis);
}

void BotDispatcher::recordCooldownEntry(uint64_t requester_key, uint32_t command_key,
                                        uint32_t now_millis) {
  int candidate = -1;
  uint32_t cooldown_millis = _config.cooldownSeconds() * 1000UL;

  for (int i = 0; i < MAX_COOLDOWN_ENTRIES; i++) {
    CooldownEntry& entry = _cooldowns[i];
    if (entry.used && entry.requester_key == requester_key && entry.command_key == command_key) {
      entry.last_millis = now_millis;
      return;
    }
    if (!entry.used && candidate < 0) {
      candidate = i;
    }
  }

  if (candidate < 0 && cooldown_millis > 0) {
    uint32_t oldest_age = 0;
    for (int i = 0; i < MAX_COOLDOWN_ENTRIES; i++) {
      const CooldownEntry& entry = _cooldowns[i];
      uint32_t age = (uint32_t) (now_millis - entry.last_millis);
      if (age >= cooldown_millis && (candidate < 0 || age > oldest_age)) {
        candidate = i;
        oldest_age = age;
      }
    }
  }

  if (candidate < 0) {
    return;
  }
  CooldownEntry& entry = _cooldowns[candidate];
  entry.requester_key = requester_key;
  entry.command_key = command_key;
  entry.last_millis = now_millis;
  entry.used = true;
}

bool BotDispatcher::keywordInUse(const char* command_id, const char* keyword) const {
  for (int i = 0; i < _registry.size(); i++) {
    BotCommand* command = _registry.at(i);
    if (strcmp(command->id(), command_id) == 0) {
      continue;
    }
    char other_keyword[BotConfig::MAX_COMMAND_KEYWORD_LENGTH + 1];
    if (_config.commandKeyword(command->id(), command->defaultKeyword(),
                               other_keyword, sizeof(other_keyword)) &&
        keywordsEqual(other_keyword, keyword)) {
      return true;
    }
  }
  return false;
}

void BotDispatcher::pruneUnknownCommands() {
  const char* ids[BotCommandRegistry::MAX_COMMANDS];
  int count = _registry.size();
  for (int i = 0; i < count; i++) {
    ids[i] = _registry.at(i)->id();
  }
  _config.retainCommands(ids, count);
}

uint32_t BotDispatcher::commandKey(const char* id) {
  uint32_t hash = 2166136261U;
  while (id && *id) {
    hash = (hash ^ (unsigned char) *id) * 16777619U;
    id++;
  }
  return hash ? hash : 1;
}
