#include "bot/BotConfig.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

namespace {

const uint8_t BOT_CONFIG_MAGIC[4] = {'P', 'B', 'C', '4'};
const uint8_t BOT_CONFIG_HEADER_LENGTH = 12;
const uint8_t BOT_CONFIG_MAX_BLOB_LENGTH = 255;
const uint8_t BOT_CONFIG_FLAG_ENABLED = 0x01;
const uint8_t BOT_CONFIG_FLAG_REQUIRE_MENTION = 0x02;
const uint8_t BOT_CONFIG_FLAG_IGNORE_SELF = 0x04;
const uint8_t BOT_CONFIG_FLAG_USE_EMOJI = 0x08;
const uint8_t BOT_CONFIG_KNOWN_FLAGS = 0x0F;
const uint8_t BOT_CONFIG_ENABLED_OVERRIDE_DISABLED = 1;
const uint8_t BOT_CONFIG_ENABLED_OVERRIDE_ENABLED = 2;
const char* BOT_CONFIG_DEFAULT_CHANNELS = "#bot";

uint32_t readUInt32LE(const uint8_t* data) {
  return (uint32_t) data[0] |
      ((uint32_t) data[1] << 8) |
      ((uint32_t) data[2] << 16) |
      ((uint32_t) data[3] << 24);
}

void writeUInt32LE(uint8_t* data, uint32_t value) {
  data[0] = value & 0xFF;
  data[1] = (value >> 8) & 0xFF;
  data[2] = (value >> 16) & 0xFF;
  data[3] = (value >> 24) & 0xFF;
}

uint32_t checksum(const uint8_t* data, size_t length) {
  uint32_t hash = 2166136261U;
  while (length--) {
    hash = (hash ^ *data++) * 16777619U;
  }
  return hash;
}

bool asciiEqualIgnoreCase(const char* left, const char* right, size_t length) {
  for (size_t i = 0; i < length; i++) {
    if (tolower((unsigned char) left[i]) != tolower((unsigned char) right[i])) {
      return false;
    }
  }
  return true;
}

}  // namespace

bool BotConfig::load() {
  reset();
  if (!_store) {
    return false;
  }

  uint8_t data[BOT_CONFIG_MAX_BLOB_LENGTH + 1];
  uint8_t length = _store->load(data, BOT_CONFIG_MAX_BLOB_LENGTH);
  if (length == 0) {
    return true;
  }
  if (!parse(data, length)) {
    reset();
    return false;
  }
  return true;
}

bool BotConfig::save() const {
  if (!_store) {
    return false;
  }

  uint8_t data[BOT_CONFIG_MAX_BLOB_LENGTH + 1];
  uint8_t length = 0;
  if (!serialize(data, &length)) {
    return false;
  }
  return _store->save(data, length);
}

bool BotConfig::setEnabled(bool enabled) {
  bool previous = _enabled;
  _enabled = enabled;
  if (!save()) {
    _enabled = previous;
    return false;
  }
  return true;
}

bool BotConfig::setRequireMention(bool required) {
  bool previous = _require_mention;
  _require_mention = required;
  if (!save()) {
    _require_mention = previous;
    return false;
  }
  return true;
}

bool BotConfig::setIgnoreSelf(bool ignore) {
  bool previous = _ignore_self;
  _ignore_self = ignore;
  if (!save()) {
    _ignore_self = previous;
    return false;
  }
  return true;
}

bool BotConfig::setUseEmoji(bool enabled) {
  bool previous = _use_emoji;
  _use_emoji = enabled;
  if (!save()) {
    _use_emoji = previous;
    return false;
  }
  return true;
}

bool BotConfig::setCooldownSeconds(uint32_t seconds) {
  if (seconds > MAX_COOLDOWN_SECONDS) {
    return false;
  }
  uint32_t previous = _cooldown_seconds;
  _cooldown_seconds = seconds;
  if (!save()) {
    _cooldown_seconds = previous;
    return false;
  }
  return true;
}

bool BotConfig::setLocation(const char* location) {
  if (!validLocation(location)) {
    return false;
  }

  char previous[MAX_LOCATION_LENGTH + 1];
  strncpy(previous, _location, sizeof(previous) - 1);
  previous[sizeof(previous) - 1] = 0;
  strncpy(_location, location, sizeof(_location) - 1);
  _location[sizeof(_location) - 1] = 0;
  if (!save()) {
    strncpy(_location, previous, sizeof(_location) - 1);
    _location[sizeof(_location) - 1] = 0;
    return false;
  }
  return true;
}

bool BotConfig::commandEnabled(const char* id, bool default_enabled) const {
  int index = findCommand(id);
  if (index >= 0 && _commands[index].has_enabled) {
    return _commands[index].enabled;
  }
  return default_enabled;
}

bool BotConfig::commandKeyword(const char* id, const char* default_keyword,
                                char* keyword, size_t keyword_size) const {
  if (!id || !keyword || keyword_size == 0) {
    return false;
  }

  int index = findCommand(id);
  const char* source = default_keyword;
  if (index >= 0 && _commands[index].has_keyword) {
    source = _commands[index].keyword;
  }
  if (!source) {
    return false;
  }

  strncpy(keyword, source, keyword_size - 1);
  keyword[keyword_size - 1] = 0;
  return true;
}

bool BotConfig::setChannels(const char* channels) {
  char normalized[MAX_CHANNEL_ALLOWLIST_LENGTH + 1];
  if (!normalizeChannels(channels, normalized, sizeof(normalized))) {
    return false;
  }

  char previous[MAX_CHANNEL_ALLOWLIST_LENGTH + 1];
  strncpy(previous, _channels, sizeof(previous) - 1);
  previous[sizeof(previous) - 1] = 0;
  strncpy(_channels, normalized, sizeof(_channels) - 1);
  _channels[sizeof(_channels) - 1] = 0;
  if (!save()) {
    strncpy(_channels, previous, sizeof(_channels) - 1);
    _channels[sizeof(_channels) - 1] = 0;
    return false;
  }
  return true;
}

bool BotConfig::channelAllowed(const char* channel_name) const {
  if (!channel_name || !*channel_name) {
    return false;
  }

  size_t channel_length = strlen(channel_name);
  if (channel_length > MAX_CHANNEL_NAME_LENGTH) {
    return false;
  }

  const char* entry = _channels;
  while (entry && *entry) {
    const char* separator = strchr(entry, ',');
    const char* end = separator ? separator : entry + strlen(entry);
    size_t entry_length = end - entry;
    if (entry_length == channel_length &&
        asciiEqualIgnoreCase(entry, channel_name, entry_length)) {
      return true;
    }
    entry = separator ? separator + 1 : NULL;
  }
  return false;
}

bool BotConfig::setCommandEnabled(const char* id, bool enabled) {
  if (!validCommandId(id)) {
    return false;
  }

  int index = findOrCreateCommand(id);
  if (index < 0) {
    return false;
  }

  bool previous_has_enabled = _commands[index].has_enabled;
  bool previous_enabled = _commands[index].enabled;
  _commands[index].has_enabled = true;
  _commands[index].enabled = enabled;
  if (!save()) {
    _commands[index].has_enabled = previous_has_enabled;
    _commands[index].enabled = previous_enabled;
    return false;
  }
  return true;
}

bool BotConfig::setCommandKeyword(const char* id, const char* keyword) {
  if (!validCommandId(id) || !validCommandKeyword(keyword)) {
    return false;
  }

  int index = findOrCreateCommand(id);
  if (index < 0) {
    return false;
  }

  char previous[MAX_COMMAND_KEYWORD_LENGTH + 1];
  bool previous_has_keyword = _commands[index].has_keyword;
  strncpy(previous, _commands[index].keyword, sizeof(previous) - 1);
  previous[sizeof(previous) - 1] = 0;

  strncpy(_commands[index].keyword, keyword, sizeof(_commands[index].keyword) - 1);
  _commands[index].keyword[sizeof(_commands[index].keyword) - 1] = 0;
  _commands[index].has_keyword = true;
  if (!save()) {
    strncpy(_commands[index].keyword, previous, sizeof(_commands[index].keyword) - 1);
    _commands[index].keyword[sizeof(_commands[index].keyword) - 1] = 0;
    _commands[index].has_keyword = previous_has_keyword;
    return false;
  }
  return true;
}

bool BotConfig::retainCommands(const char* const* ids, int count) {
  CommandEntry previous[MAX_COMMANDS];
  memcpy(previous, _commands, sizeof(previous));
  int previous_count = _command_count;

  int retained = 0;
  for (int i = 0; i < _command_count; i++) {
    bool keep = false;
    for (int j = 0; j < count; j++) {
      if (ids[j] && strcmp(_commands[i].id, ids[j]) == 0) {
        keep = true;
        break;
      }
    }
    if (keep) {
      _commands[retained++] = _commands[i];
    }
  }

  if (retained == previous_count) {
    return true;
  }
  memset(_commands + retained, 0, sizeof(_commands) - retained * sizeof(_commands[0]));
  _command_count = retained;
  if (!save()) {
    memcpy(_commands, previous, sizeof(previous));
    _command_count = previous_count;
    return false;
  }
  return true;
}

bool BotConfig::validCommandId(const char* id) {
  if (!id || !*id || strlen(id) > MAX_COMMAND_ID_LENGTH) {
    return false;
  }
  for (const char* p = id; *p; p++) {
    if (!isalnum((unsigned char) *p) && *p != '_' && *p != '-') {
      return false;
    }
  }
  return true;
}

bool BotConfig::validCommandKeyword(const char* keyword) {
  if (!keyword || !*keyword || strlen(keyword) > MAX_COMMAND_KEYWORD_LENGTH) {
    return false;
  }
  for (const char* p = keyword; *p; p++) {
    if ((unsigned char) *p < 0x20 ||
        *p == ';' || *p == '=' || *p == '|' || *p == ':') {
      return false;
    }
  }
  return true;
}

bool BotConfig::validLocation(const char* location) {
  if (!location || strlen(location) > MAX_LOCATION_LENGTH) {
    return false;
  }
  for (const char* p = location; *p; p++) {
    if ((unsigned char) *p < 0x20) {
      return false;
    }
  }
  return true;
}

bool BotConfig::normalizeChannels(const char* channels, char* output, size_t output_size) {
  if (!channels || !output || output_size == 0) {
    return false;
  }
  output[0] = 0;
  size_t used = 0;
  const char* p = channels;

  while (*p) {
    while (isspace((unsigned char) *p)) {
      p++;
    }
    if (!*p) {
      break;
    }
    if (*p == ',') {
      return false;
    }

    const char* start = p;
    const char* separator = strchr(p, ',');
    const char* end = separator ? separator : p + strlen(p);
    while (end > start && isspace((unsigned char) *(end - 1))) {
      end--;
    }
    size_t name_length = end - start;
    if (name_length == 0 || name_length > MAX_CHANNEL_NAME_LENGTH) {
      return false;
    }
    for (const char* q = start; q < end; q++) {
      if ((unsigned char) *q < 0x20) {
        return false;
      }
    }

    size_t required = name_length + (used ? 1 : 0);
    if (used + required >= output_size) {
      return false;
    }
    if (used) {
      output[used++] = ',';
    }
    memcpy(output + used, start, name_length);
    used += name_length;
    output[used] = 0;

    if (!separator) {
      break;
    }
    p = separator + 1;
    if (!*p) {
      return false;
    }
  }
  return true;
}

void BotConfig::reset() {
  _enabled = DEFAULT_ENABLED;
  _require_mention = DEFAULT_REQUIRE_MENTION;
  _ignore_self = DEFAULT_IGNORE_SELF;
  _use_emoji = DEFAULT_USE_EMOJI;
  _cooldown_seconds = DEFAULT_COOLDOWN_SECONDS;
  _location[0] = 0;
  strncpy(_channels, BOT_CONFIG_DEFAULT_CHANNELS, sizeof(_channels) - 1);
  _channels[sizeof(_channels) - 1] = 0;
  memset(_commands, 0, sizeof(_commands));
  _command_count = 0;
}

int BotConfig::findCommand(const char* id) const {
  if (!id) {
    return -1;
  }
  for (int i = 0; i < _command_count; i++) {
    if (strcmp(_commands[i].id, id) == 0) {
      return i;
    }
  }
  return -1;
}

int BotConfig::findOrCreateCommand(const char* id) {
  int index = findCommand(id);
  if (index >= 0) {
    return index;
  }
  if (_command_count >= MAX_COMMANDS) {
    return -1;
  }

  index = _command_count++;
  memset(&_commands[index], 0, sizeof(_commands[index]));
  strncpy(_commands[index].id, id, sizeof(_commands[index].id) - 1);
  _commands[index].id[sizeof(_commands[index].id) - 1] = 0;
  return index;
}

bool BotConfig::serialize(uint8_t* output, uint8_t* length) const {
  if (!output || !length) {
    return false;
  }

  uint8_t used = 0;
  memcpy(output, BOT_CONFIG_MAGIC, sizeof(BOT_CONFIG_MAGIC));
  used += sizeof(BOT_CONFIG_MAGIC);

  uint8_t flags = 0;
  if (_enabled) {
    flags |= BOT_CONFIG_FLAG_ENABLED;
  }
  if (_require_mention) {
    flags |= BOT_CONFIG_FLAG_REQUIRE_MENTION;
  }
  if (_ignore_self) {
    flags |= BOT_CONFIG_FLAG_IGNORE_SELF;
  }
  if (_use_emoji) {
    flags |= BOT_CONFIG_FLAG_USE_EMOJI;
  }
  output[used++] = flags;
  output[used++] = (uint8_t) _command_count;
  writeUInt32LE(output + used, _cooldown_seconds);
  used += 4;

  size_t location_length = strlen(_location);
  output[used++] = (uint8_t) location_length;
  if (location_length) {
    memcpy(output + used, _location, location_length);
    used += location_length;
  }

  size_t channels_length = strlen(_channels);
  if (used + channels_length + 1 > BOT_CONFIG_MAX_BLOB_LENGTH) {
    return false;
  }
  output[used++] = (uint8_t) channels_length;
  if (channels_length) {
    memcpy(output + used, _channels, channels_length);
    used += channels_length;
  }

  for (int i = 0; i < _command_count; i++) {
    const CommandEntry& entry = _commands[i];
    size_t id_length = strlen(entry.id);
    size_t keyword_length = entry.has_keyword ? strlen(entry.keyword) : 0;
    size_t required = 1 + id_length + 1 + keyword_length + 1;
    if (used + required > BOT_CONFIG_MAX_BLOB_LENGTH) {
      return false;
    }

    output[used++] = (uint8_t) id_length;
    memcpy(output + used, entry.id, id_length);
    used += id_length;
    output[used++] = (uint8_t) keyword_length;
    if (keyword_length) {
      memcpy(output + used, entry.keyword, keyword_length);
      used += keyword_length;
    }

    uint8_t enabled_state = 0;
    if (entry.has_enabled) {
      enabled_state = entry.enabled
          ? BOT_CONFIG_ENABLED_OVERRIDE_ENABLED : BOT_CONFIG_ENABLED_OVERRIDE_DISABLED;
    }
    output[used++] = enabled_state;
  }

  if (used + 4 > BOT_CONFIG_MAX_BLOB_LENGTH) {
    return false;
  }
  writeUInt32LE(output + used, checksum(output, used));
  used += 4;

  *length = used;
  return true;
}

bool BotConfig::parse(const uint8_t* data, uint8_t length) {
  const uint8_t checksum_length = 4;
  if (!data || length < BOT_CONFIG_HEADER_LENGTH + checksum_length ||
      memcmp(data, BOT_CONFIG_MAGIC, sizeof(BOT_CONFIG_MAGIC)) != 0) {
    return false;
  }

  uint8_t payload_length = length - checksum_length;
  uint32_t expected_checksum = readUInt32LE(data + payload_length);
  if (checksum(data, payload_length) != expected_checksum) {
    return false;
  }

  uint8_t flags = data[4];
  uint8_t command_count = data[5];
  uint32_t cooldown_seconds = readUInt32LE(data + 6);
  if ((flags & ~BOT_CONFIG_KNOWN_FLAGS) != 0 ||
      command_count > MAX_COMMANDS || cooldown_seconds > MAX_COOLDOWN_SECONDS) {
    return false;
  }

  CommandEntry commands[MAX_COMMANDS];
  memset(commands, 0, sizeof(commands));
  char location[MAX_LOCATION_LENGTH + 1];
  memset(location, 0, sizeof(location));

  uint8_t used = 10;
  if (used >= payload_length) {
    return false;
  }
  uint8_t location_length = data[used++];
  if (location_length > MAX_LOCATION_LENGTH || used + location_length > payload_length) {
    return false;
  }
  if (location_length) {
    memcpy(location, data + used, location_length);
    location[location_length] = 0;
    used += location_length;
  }
  if (!validLocation(location)) {
    return false;
  }

  char channels[MAX_CHANNEL_ALLOWLIST_LENGTH + 1];
  memset(channels, 0, sizeof(channels));
  if (used >= payload_length) {
    return false;
  }
  uint8_t channels_length = data[used++];
  if (channels_length > MAX_CHANNEL_ALLOWLIST_LENGTH ||
      used + channels_length > payload_length) {
    return false;
  }
  if (channels_length) {
    memcpy(channels, data + used, channels_length);
    channels[channels_length] = 0;
    used += channels_length;
  }
  char normalized_channels[MAX_CHANNEL_ALLOWLIST_LENGTH + 1];
  if (!normalizeChannels(channels, normalized_channels, sizeof(normalized_channels)) ||
      strcmp(channels, normalized_channels) != 0) {
    return false;
  }

  for (uint8_t i = 0; i < command_count; i++) {
    if (used >= payload_length) {
      return false;
    }
    uint8_t id_length = data[used++];
    if (id_length == 0 || id_length > MAX_COMMAND_ID_LENGTH ||
        used + id_length >= payload_length) {
      return false;
    }
    memcpy(commands[i].id, data + used, id_length);
    commands[i].id[id_length] = 0;
    used += id_length;

    if (used >= payload_length) {
      return false;
    }
    uint8_t keyword_length = data[used++];
    if (keyword_length > MAX_COMMAND_KEYWORD_LENGTH ||
        used + keyword_length >= payload_length) {
      return false;
    }
    if (keyword_length) {
      memcpy(commands[i].keyword, data + used, keyword_length);
      commands[i].keyword[keyword_length] = 0;
      commands[i].has_keyword = true;
      used += keyword_length;
    }

    if (used >= payload_length) {
      return false;
    }
    uint8_t enabled_state = data[used++];
    if (enabled_state == BOT_CONFIG_ENABLED_OVERRIDE_DISABLED) {
      commands[i].has_enabled = true;
      commands[i].enabled = false;
    } else if (enabled_state == BOT_CONFIG_ENABLED_OVERRIDE_ENABLED) {
      commands[i].has_enabled = true;
      commands[i].enabled = true;
    } else if (enabled_state != 0) {
      return false;
    }

    if (!validCommandId(commands[i].id) ||
        (commands[i].has_keyword && !validCommandKeyword(commands[i].keyword))) {
      return false;
    }
    for (uint8_t j = 0; j < i; j++) {
      if (strcmp(commands[i].id, commands[j].id) == 0) {
        return false;
      }
    }
  }

  if (used != payload_length) {
    return false;
  }

  _enabled = (flags & BOT_CONFIG_FLAG_ENABLED) != 0;
  _require_mention = (flags & BOT_CONFIG_FLAG_REQUIRE_MENTION) != 0;
  _ignore_self = (flags & BOT_CONFIG_FLAG_IGNORE_SELF) != 0;
  _use_emoji = (flags & BOT_CONFIG_FLAG_USE_EMOJI) != 0;
  _cooldown_seconds = cooldown_seconds;
  strncpy(_location, location, sizeof(_location) - 1);
  _location[sizeof(_location) - 1] = 0;
  strncpy(_channels, channels, sizeof(_channels) - 1);
  _channels[sizeof(_channels) - 1] = 0;
  memcpy(_commands, commands, sizeof(commands));
  _command_count = command_count;
  return true;
}
