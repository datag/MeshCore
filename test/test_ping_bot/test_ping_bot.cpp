#include <gtest/gtest.h>

#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "../../examples/companion_radio/bot/BotConfig.h"
#include "../../examples/companion_radio/bot/BotDispatcher.h"
#include "../../examples/companion_radio/bot/commands/PingCommand.h"
#include "../../src/Packet.h"

class MemoryBotConfigStore : public BotConfigStore {
public:
  uint8_t load(uint8_t* data, uint8_t max_length) override {
    if (_data.size() > max_length) {
      return 0;
    }
    memcpy(data, _data.data(), _data.size());
    return (uint8_t) _data.size();
  }

  bool save(const uint8_t* data, uint8_t length) override {
    _data.assign(data, data + length);
    return true;
  }

  void setData(const uint8_t* data, size_t length) {
    _data.assign(data, data + length);
  }

  const std::vector<uint8_t>& bytes() const {
    return _data;
  }

private:
  std::vector<uint8_t> _data;
};

class InfoCommand : public BotCommand {
public:
  const char* id() const override { return "info"; }
  const char* defaultKeyword() const override { return "!info"; }

  size_t handle(const BotRequestContext&, char* reply, size_t reply_size) override {
    int written = snprintf(reply, reply_size, "info");
    return written < 0 ? 0 : (size_t) written;
  }
};

class UnterminatedCommand : public BotCommand {
public:
  const char* id() const override { return "unterminated"; }
  const char* defaultKeyword() const override { return "!unterminated"; }

  size_t handle(const BotRequestContext&, char* reply, size_t) override {
    reply[0] = 'o';
    reply[1] = 'k';
    return 2;
  }
};

class InvalidIdCommand : public BotCommand {
public:
  const char* id() const override { return "invalid id"; }
  const char* defaultKeyword() const override { return "!invalid"; }

  size_t handle(const BotRequestContext&, char* reply, size_t reply_size) override {
    int written = snprintf(reply, reply_size, "invalid");
    return written < 0 ? 0 : (size_t) written;
  }
};

class DuplicateKeywordCommand : public BotCommand {
public:
  const char* id() const override { return "duplicate"; }
  const char* defaultKeyword() const override { return "!ping"; }

  size_t handle(const BotRequestContext&, char* reply, size_t reply_size) override {
    int written = snprintf(reply, reply_size, "duplicate");
    return written < 0 ? 0 : (size_t) written;
  }
};

class DisabledCommand : public BotCommand {
public:
  const char* id() const override { return "disabled"; }
  const char* defaultKeyword() const override { return "!disabled"; }
  bool defaultEnabled() const override { return false; }

  size_t handle(const BotRequestContext&, char* reply, size_t reply_size) override {
    int written = snprintf(reply, reply_size, "disabled");
    return written < 0 ? 0 : (size_t) written;
  }
};

BotRequestContext makeRequest(const char* message, uint64_t requester_key = 1) {
  BotRequestContext request = {};
  request.requester = "alice";
  request.message = message;
  request.mention_name = "my-bot";
  request.location = "";
  request.requester_key = requester_key;
  request.is_self = false;
  request.direct_route = false;
  request.hops = 2;
  request.path = nullptr;
  request.path_count = 0;
  request.path_hash_size = 1;
  request.path_byte_length = 0;
  request.snr = 8.0f;
  request.rssi = -64.0f;
  request.max_reply_length = 160;
  return request;
}

bool dispatch(BotDispatcher& dispatcher, const BotRequestContext& request, uint32_t now_millis,
              char* reply, size_t reply_size) {
  char command_id[BotConfig::MAX_COMMAND_ID_LENGTH + 1];
  if (!dispatcher.handleIncoming(request, now_millis, reply, reply_size,
                                 command_id, sizeof(command_id))) {
    return false;
  }
  dispatcher.recordCooldown(request.requester_key, command_id, now_millis);
  return true;
}

TEST(Packet, StoresRssiWithPacket) {
  mesh::Packet packet;
  packet._rssi = -73;
  EXPECT_FLOAT_EQ(-73.0f, packet.getRSSI());
}

TEST(BotConfig, UsesSafeDefaults) {
  MemoryBotConfigStore store;
  BotConfig config(&store);

  EXPECT_FALSE(config.enabled());
  EXPECT_TRUE(config.requireMention());
  EXPECT_TRUE(config.ignoreSelf());
  EXPECT_FALSE(config.useEmoji());
  EXPECT_EQ(60U, config.cooldownSeconds());
  EXPECT_STREQ("", config.location());
  EXPECT_STREQ("#bot", config.channels());
  EXPECT_TRUE(config.commandEnabled("ping", true));
}

TEST(BotConfig, RejectsCorruptStoredData) {
  MemoryBotConfigStore store;
  const uint8_t invalid_data[] = {'X', 'X', 'X', 'X'};
  store.setData(invalid_data, sizeof(invalid_data));

  BotConfig config(&store);
  EXPECT_FALSE(config.load());
  EXPECT_FALSE(config.enabled());
  EXPECT_EQ(60U, config.cooldownSeconds());
  EXPECT_STREQ("", config.location());
}

TEST(BotConfig, RejectsChecksumMismatch) {
  MemoryBotConfigStore store;
  BotConfig config(&store);
  ASSERT_TRUE(config.setEnabled(true));

  std::vector<uint8_t> data = store.bytes();
  ASSERT_FALSE(data.empty());
  data[0] ^= 0xFF;
  store.setData(data.data(), data.size());

  BotConfig loaded(&store);
  EXPECT_FALSE(loaded.load());
  EXPECT_FALSE(loaded.enabled());
}

TEST(BotConfig, PersistsGlobalCommandAndLocationSettings) {
  MemoryBotConfigStore store;
  BotConfig config(&store);

  ASSERT_TRUE(config.setEnabled(true));
  ASSERT_TRUE(config.setRequireMention(false));
  ASSERT_TRUE(config.setIgnoreSelf(false));
  ASSERT_TRUE(config.setCooldownSeconds(90));
  ASSERT_TRUE(config.setLocation("87656"));
  ASSERT_TRUE(config.setChannels("#bot,Ops Room"));
  ASSERT_TRUE(config.setUseEmoji(true));
  ASSERT_TRUE(config.setCommandKeyword("ping", "ping"));
  ASSERT_TRUE(config.setCommandEnabled("ping", false));

  BotConfig loaded(&store);
  ASSERT_TRUE(loaded.load());
  EXPECT_TRUE(loaded.enabled());
  EXPECT_FALSE(loaded.requireMention());
  EXPECT_FALSE(loaded.ignoreSelf());
  EXPECT_TRUE(loaded.useEmoji());
  EXPECT_EQ(90U, loaded.cooldownSeconds());
  EXPECT_STREQ("87656", loaded.location());
  EXPECT_STREQ("#bot,Ops Room", loaded.channels());
  EXPECT_TRUE(loaded.channelAllowed("#BOT"));
  EXPECT_TRUE(loaded.channelAllowed("Ops Room"));
  EXPECT_FALSE(loaded.channelAllowed("Public"));

  char keyword[32];
  ASSERT_TRUE(loaded.commandKeyword("ping", "!ping", keyword, sizeof(keyword)));
  EXPECT_STREQ("ping", keyword);
  EXPECT_FALSE(loaded.commandEnabled("ping", true));
}

TEST(BotConfig, SupportsFourCommandOverrides) {
  MemoryBotConfigStore store;
  BotConfig config(&store);

  ASSERT_TRUE(config.setCommandKeyword("one", "!one"));
  ASSERT_TRUE(config.setCommandKeyword("two", "!two"));
  ASSERT_TRUE(config.setCommandKeyword("three", "!three"));
  ASSERT_TRUE(config.setCommandKeyword("four", "!four"));
  EXPECT_FALSE(config.setCommandKeyword("five", "!five"));
}

TEST(BotDispatcher, RejectsInvalidCommandDefinition) {
  MemoryBotConfigStore store;
  BotConfig config(&store);
  BotDispatcher dispatcher(config);
  InvalidIdCommand invalid_command;
  DuplicateKeywordCommand duplicate_command;

  EXPECT_FALSE(dispatcher.registerCommand(&invalid_command));
  EXPECT_FALSE(dispatcher.registerCommand(&duplicate_command));
}

TEST(BotDispatcher, TerminatesCommandReply) {
  MemoryBotConfigStore store;
  BotConfig config(&store);
  BotDispatcher dispatcher(config);
  UnterminatedCommand unterminated_command;
  ASSERT_TRUE(dispatcher.registerCommand(&unterminated_command));
  ASSERT_TRUE(config.setEnabled(true));
  ASSERT_TRUE(config.setRequireMention(false));

  char reply[160] = {'x'};
  EXPECT_TRUE(dispatch(dispatcher, makeRequest("!unterminated"), 1000, reply, sizeof(reply)));
  EXPECT_STREQ("ok", reply);
}

TEST(BotDispatcher, DoesNothingWhileDisabled) {
  MemoryBotConfigStore store;
  BotConfig config(&store);
  BotDispatcher dispatcher(config);

  char reply[160];
  EXPECT_FALSE(dispatch(dispatcher, makeRequest("!ping"), 1000, reply, sizeof(reply)));
}

TEST(BotDispatcher, RequiresMentionAndExactKeyword) {
  MemoryBotConfigStore store;
  BotConfig config(&store);
  BotDispatcher dispatcher(config);
  ASSERT_TRUE(config.setEnabled(true));

  auto channelRequest = [](const char* message, uint64_t requester_key = 1) {
    BotRequestContext request = makeRequest(message, requester_key);
    request.is_channel = true;
    request.channel_name = "#bot";
    return request;
  };

  char reply[160];
  EXPECT_TRUE(
      dispatch(dispatcher, channelRequest("@[MY-BOT] !PING"), 1000, reply, sizeof(reply)));
  EXPECT_STREQ("@[alice] hops=2 path=- snr=8.0dB rssi=-64dBm", reply);
  EXPECT_TRUE(dispatch(dispatcher, channelRequest("hello @[my-bot]: !PING", 2), 1500,
                        reply, sizeof(reply)));

  EXPECT_FALSE(dispatch(dispatcher, channelRequest("!ping"), 2000, reply, sizeof(reply)));
  EXPECT_FALSE(dispatch(dispatcher, channelRequest("@my-bot !ping"), 3000, reply, sizeof(reply)));
  EXPECT_FALSE(dispatch(dispatcher, channelRequest("@[my-bot] !pinger"), 4000, reply, sizeof(reply)));
}

TEST(BotDispatcher, NeverRequiresMentionInDirectMessage) {
  MemoryBotConfigStore store;
  BotConfig config(&store);
  BotDispatcher dispatcher(config);
  ASSERT_TRUE(config.setEnabled(true));
  ASSERT_TRUE(config.setRequireMention(true));

  char reply[160];
  // In a DM the keyword alone is enough, without mentioning the bot name.
  EXPECT_TRUE(dispatch(dispatcher, makeRequest("!ping"), 1000, reply, sizeof(reply)));
  // A DM reply carries no requester mention.
  EXPECT_STREQ("hops=2 path=- snr=8.0dB rssi=-64dBm", reply);
}

TEST(BotDispatcher, SupportsKeywordWithoutMention) {
  MemoryBotConfigStore store;
  BotConfig config(&store);
  BotDispatcher dispatcher(config);
  ASSERT_TRUE(config.setEnabled(true));
  ASSERT_TRUE(config.setRequireMention(false));

  char reply[160];
  EXPECT_TRUE(dispatch(dispatcher, makeRequest("!ping"), 1000, reply, sizeof(reply)));
}

TEST(BotDispatcher, EnforcesChannelAllowlist) {
  MemoryBotConfigStore store;
  BotConfig config(&store);
  BotDispatcher dispatcher(config);
  ASSERT_TRUE(config.setEnabled(true));
  ASSERT_TRUE(config.setRequireMention(false));

  char reply[160];
  BotRequestContext request = makeRequest("!ping");
  request.is_channel = true;
  request.channel_name = "Public";
  EXPECT_FALSE(dispatch(dispatcher, request, 1000, reply, sizeof(reply)));

  request.channel_name = "#bot";
  EXPECT_TRUE(dispatch(dispatcher, request, 2000, reply, sizeof(reply)));
}

TEST(BotDispatcher, IgnoresSelfUnlessDisabled) {
  MemoryBotConfigStore store;
  BotConfig config(&store);
  BotDispatcher dispatcher(config);
  ASSERT_TRUE(config.setEnabled(true));
  ASSERT_TRUE(config.setRequireMention(false));

  char reply[160];
  BotRequestContext request = makeRequest("!ping");
  request.is_self = true;
  EXPECT_FALSE(dispatch(dispatcher, request, 1000, reply, sizeof(reply)));

  ASSERT_TRUE(config.setIgnoreSelf(false));
  EXPECT_TRUE(dispatch(dispatcher, request, 2000, reply, sizeof(reply)));
}

TEST(BotDispatcher, AppliesCooldownPerRequesterAndCommand) {
  MemoryBotConfigStore store;
  BotConfig config(&store);
  BotDispatcher dispatcher(config);
  InfoCommand info_command;
  ASSERT_TRUE(dispatcher.registerCommand(&info_command));
  ASSERT_TRUE(config.setEnabled(true));
  ASSERT_TRUE(config.setRequireMention(false));

  char reply[160];
  BotRequestContext request = makeRequest("!ping", 10);
  EXPECT_TRUE(dispatch(dispatcher, request, 1000, reply, sizeof(reply)));
  EXPECT_FALSE(dispatch(dispatcher, request, 2000, reply, sizeof(reply)));

  BotRequestContext combined_request = makeRequest("!ping !info", 10);
  EXPECT_TRUE(dispatch(dispatcher, combined_request, 2000, reply, sizeof(reply)));
  EXPECT_STREQ("info", reply);

  EXPECT_TRUE(dispatch(dispatcher, request, 61000, reply, sizeof(reply)));

  BotRequestContext other_requester = makeRequest("!ping", 20);
  EXPECT_TRUE(dispatch(dispatcher, other_requester, 2000, reply, sizeof(reply)));
}

TEST(BotDispatcher, DoesNotEvictActiveCooldown) {
  MemoryBotConfigStore store;
  BotConfig config(&store);
  BotDispatcher dispatcher(config);
  ASSERT_TRUE(config.setEnabled(true));
  ASSERT_TRUE(config.setRequireMention(false));

  char reply[160];
  for (uint64_t requester = 0; requester <= BotDispatcher::MAX_COOLDOWN_ENTRIES; requester++) {
    ASSERT_TRUE(dispatch(dispatcher, makeRequest("!ping", requester), 1000, reply, sizeof(reply)));
  }

  EXPECT_FALSE(dispatch(dispatcher, makeRequest("!ping", 0), 2000, reply, sizeof(reply)));
}

TEST(BotDispatcher, UsesCommandSpecificKeyword) {
  MemoryBotConfigStore store;
  BotConfig config(&store);
  BotDispatcher dispatcher(config);
  ASSERT_TRUE(config.setEnabled(true));
  ASSERT_TRUE(config.setRequireMention(false));
  ASSERT_TRUE(config.setCommandKeyword("ping", "ping"));

  char reply[160];
  EXPECT_TRUE(dispatch(dispatcher, makeRequest("ping"), 1000, reply, sizeof(reply)));
  EXPECT_FALSE(dispatch(dispatcher, makeRequest("!ping"), 2000, reply, sizeof(reply)));
}

TEST(BotDispatcher, RejectsDuplicateCommandKeyword) {
  MemoryBotConfigStore store;
  BotConfig config(&store);
  BotDispatcher dispatcher(config);
  InfoCommand info_command;
  ASSERT_TRUE(dispatcher.registerCommand(&info_command));

  char reply[166];
  EXPECT_TRUE(dispatcher.handleCliCommand("set bot.command.ping.keyword !info", reply));
  EXPECT_STREQ("Error, keyword already in use", reply);

  char keyword[32];
  ASSERT_TRUE(config.commandKeyword("ping", "!ping", keyword, sizeof(keyword)));
  EXPECT_STREQ("!ping", keyword);
}

TEST(BotDispatcher, DoesNotEnableCommandDisabledByDefault) {
  MemoryBotConfigStore store;
  BotConfig config(&store);
  BotDispatcher dispatcher(config);
  DisabledCommand disabled_command;
  ASSERT_TRUE(dispatcher.registerCommand(&disabled_command));
  ASSERT_TRUE(config.setEnabled(true));
  ASSERT_TRUE(config.setRequireMention(false));
  ASSERT_TRUE(config.setCommandKeyword("disabled", "!disabled"));

  char reply[160];
  EXPECT_FALSE(dispatch(dispatcher, makeRequest("!disabled"), 1000, reply, sizeof(reply)));
}

TEST(PingCommand, FormatsPathAndMetrics) {
  MemoryBotConfigStore store;
  BotConfig config(&store);
  BotDispatcher dispatcher(config);
  ASSERT_TRUE(config.setEnabled(true));
  ASSERT_TRUE(config.setRequireMention(false));

  const uint8_t path[] = {0x7A, 0x2C};
  BotRequestContext request = makeRequest("!ping");
  request.path = path;
  request.path_count = 2;
  request.path_hash_size = 1;
  request.path_byte_length = 2;

  char reply[160];
  EXPECT_TRUE(dispatch(dispatcher, request, 1000, reply, sizeof(reply)));
  EXPECT_STREQ("hops=2 path=7A.2C snr=8.0dB rssi=-64dBm", reply);
}

TEST(PingCommand, IncludesConfiguredLocation) {
  MemoryBotConfigStore store;
  BotConfig config(&store);
  BotDispatcher dispatcher(config);
  ASSERT_TRUE(config.setEnabled(true));
  ASSERT_TRUE(config.setRequireMention(false));
  ASSERT_TRUE(config.setLocation("87656"));

  BotRequestContext request = makeRequest("!ping");
  request.location = config.location();
  char reply[160];
  EXPECT_TRUE(dispatch(dispatcher, request, 1000, reply, sizeof(reply)));
  EXPECT_STREQ("Pong aus 87656 hops=2 path=- snr=8.0dB rssi=-64dBm", reply);
}

TEST(PingCommand, TruncatesLongPathWithoutDroppingMetrics) {
  MemoryBotConfigStore store;
  BotConfig config(&store);
  BotDispatcher dispatcher(config);
  ASSERT_TRUE(config.setEnabled(true));
  ASSERT_TRUE(config.setRequireMention(false));

  uint8_t path[40];
  memset(path, 0xA5, sizeof(path));
  BotRequestContext request = makeRequest("!ping");
  request.path = path;
  request.path_count = sizeof(path);
  request.path_hash_size = 1;
  request.path_byte_length = sizeof(path);
  request.max_reply_length = 100;

  char reply[160];
  ASSERT_TRUE(dispatch(dispatcher, request, 1000, reply, sizeof(reply)));
  EXPECT_NE(std::string::npos, std::string(reply).find("path="));
  EXPECT_NE(std::string::npos, std::string(reply).find("..."));
  EXPECT_NE(std::string::npos, std::string(reply).find("rssi="));
}

TEST(PingCommand, AppendsEmojiWhenEnabled) {
  MemoryBotConfigStore store;
  BotConfig config(&store);
  BotDispatcher dispatcher(config);
  ASSERT_TRUE(config.setEnabled(true));
  ASSERT_TRUE(config.setRequireMention(false));
  ASSERT_TRUE(config.setCooldownSeconds(0));

  char reply[160];
  BotRequestContext request = makeRequest("!ping");
  // Default off: no emoji.
  EXPECT_TRUE(dispatch(dispatcher, request, 1000, reply, sizeof(reply)));
  EXPECT_STREQ("hops=2 path=- snr=8.0dB rssi=-64dBm", reply);

  // Enabled: a space and a UTF-8 emoji are appended.
  request.use_emoji = true;
  EXPECT_TRUE(dispatch(dispatcher, request, 2000, reply, sizeof(reply)));
  const char* base = "hops=2 path=- snr=8.0dB rssi=-64dBm";
  EXPECT_EQ(0, strncmp(reply, base, strlen(base)));
  EXPECT_EQ(' ', reply[strlen(base)]);
  // The trailing field is a multi-byte UTF-8 emoji.
  EXPECT_TRUE(((unsigned char) reply[strlen(base) + 1] & 0x80) != 0);

  // A different request selects a different emoji (pseudo-random).
  BotRequestContext other = makeRequest("!ping", 99);
  other.use_emoji = true;
  other.snr = 4.5f;
  other.rssi = -90.0f;
  char other_reply[160];
  EXPECT_TRUE(dispatch(dispatcher, other, 3000, other_reply, sizeof(other_reply)));
  EXPECT_STRNE(reply, other_reply);
}

TEST(BotDispatcher, HandlesConfigurationCli) {
  MemoryBotConfigStore store;
  BotConfig config(&store);
  BotDispatcher dispatcher(config);
  char reply[166];

  EXPECT_TRUE(dispatcher.handleCliCommand("set bot.enabled 1", reply));
  EXPECT_STREQ("OK", reply);
  EXPECT_TRUE(dispatcher.handleCliCommand("get bot.enabled", reply));
  EXPECT_STREQ("> 1", reply);

  EXPECT_TRUE(dispatcher.handleCliCommand("set bot.command.ping.keyword ping", reply));
  EXPECT_STREQ("OK", reply);
  EXPECT_TRUE(dispatcher.handleCliCommand("get bot.command.ping.keyword", reply));
  EXPECT_STREQ("> ping", reply);

  EXPECT_TRUE(dispatcher.handleCliCommand("set bot.location 87656", reply));
  EXPECT_STREQ("OK", reply);
  EXPECT_TRUE(dispatcher.handleCliCommand("get bot.location", reply));
  EXPECT_STREQ("> 87656", reply);

  EXPECT_TRUE(dispatcher.handleCliCommand("set bot.channels #bot,Ops", reply));
  EXPECT_STREQ("OK", reply);
  EXPECT_TRUE(dispatcher.handleCliCommand("get bot.channels", reply));
  EXPECT_STREQ("> #bot,Ops", reply);

  EXPECT_TRUE(dispatcher.handleCliCommand("set bot.use_emoji 1", reply));
  EXPECT_STREQ("OK", reply);
  EXPECT_TRUE(dispatcher.handleCliCommand("get bot.use_emoji", reply));
  EXPECT_STREQ("> 1", reply);

  EXPECT_TRUE(dispatcher.handleCliCommand("get bot.commands", reply));
  EXPECT_STREQ("> ping=ping=1", reply);
}

int main(int argc, char** argv) {
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
