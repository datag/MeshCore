#pragma once

#include <stddef.h>
#include <stdint.h>

class BotConfigStore {
public:
  virtual ~BotConfigStore() { }
  virtual uint8_t load(uint8_t* data, uint8_t max_length) = 0;
  virtual bool save(const uint8_t* data, uint8_t length) = 0;
};

class BotConfig {
public:
  static const bool DEFAULT_ENABLED = false;
  static const bool DEFAULT_REQUIRE_MENTION = true;
  static const bool DEFAULT_IGNORE_SELF = true;
  static const bool DEFAULT_USE_EMOJI = false;
  static const uint32_t DEFAULT_COOLDOWN_SECONDS = 60;
  static const uint32_t MAX_COOLDOWN_SECONDS = 86400;
  static const int MAX_COMMANDS = 4;
  static const size_t MAX_COMMAND_ID_LENGTH = 12;
  static const size_t MAX_COMMAND_KEYWORD_LENGTH = 20;
  static const size_t MAX_LOCATION_LENGTH = 31;
  static const size_t MAX_CHANNEL_ALLOWLIST_LENGTH = 63;
  static const size_t MAX_CHANNEL_NAME_LENGTH = 32;

  explicit BotConfig(BotConfigStore* store) : _store(store) { reset(); }

  bool load();
  bool save() const;

  bool enabled() const { return _enabled; }
  bool requireMention() const { return _require_mention; }
  bool ignoreSelf() const { return _ignore_self; }
  bool useEmoji() const { return _use_emoji; }
  uint32_t cooldownSeconds() const { return _cooldown_seconds; }
  const char* location() const { return _location; }
  const char* channels() const { return _channels; }

  bool setEnabled(bool enabled);
  bool setRequireMention(bool required);
  bool setIgnoreSelf(bool ignore);
  bool setUseEmoji(bool enabled);
  bool setCooldownSeconds(uint32_t seconds);
  bool setLocation(const char* location);
  bool setChannels(const char* channels);
  bool channelAllowed(const char* channel_name) const;

  bool commandEnabled(const char* id, bool default_enabled) const;
  bool commandKeyword(const char* id, const char* default_keyword,
                      char* keyword, size_t keyword_size) const;
  bool setCommandEnabled(const char* id, bool enabled);
  bool setCommandKeyword(const char* id, const char* keyword);
  bool retainCommands(const char* const* ids, int count);

  static bool validCommandId(const char* id);
  static bool validCommandKeyword(const char* keyword);
  static bool validLocation(const char* location);
  static bool normalizeChannels(const char* channels, char* output, size_t output_size);

private:
  struct CommandEntry {
    char id[MAX_COMMAND_ID_LENGTH + 1];
    char keyword[MAX_COMMAND_KEYWORD_LENGTH + 1];
    bool has_keyword;
    bool has_enabled;
    bool enabled;
  };

  BotConfigStore* _store;
  bool _enabled;
  bool _require_mention;
  bool _ignore_self;
  bool _use_emoji;
  uint32_t _cooldown_seconds;
  char _location[MAX_LOCATION_LENGTH + 1];
  char _channels[MAX_CHANNEL_ALLOWLIST_LENGTH + 1];
  CommandEntry _commands[MAX_COMMANDS];
  int _command_count;

  void reset();
  int findCommand(const char* id) const;
  int findOrCreateCommand(const char* id);
  bool serialize(uint8_t* output, uint8_t* length) const;
  bool parse(const uint8_t* data, uint8_t length);
};
