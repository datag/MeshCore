#pragma once

#include <stddef.h>
#include <stdint.h>

struct BotRequestContext {
  const char* requester;
  const char* message;
  const char* mention_name;
  const char* location;
  uint64_t requester_key;
  bool is_self;
  bool is_channel;
  bool use_emoji;
  const char* channel_name;
  bool direct_route;
  uint8_t hops;
  const uint8_t* path;
  uint8_t path_count;
  uint8_t path_hash_size;
  uint8_t path_byte_length;
  float snr;
  float rssi;
  size_t max_reply_length;
};

class BotCommand {
public:
  virtual ~BotCommand() { }

  virtual const char* id() const = 0;
  virtual const char* defaultKeyword() const = 0;
  virtual bool defaultEnabled() const { return true; }
  virtual size_t handle(const BotRequestContext& request, char* reply, size_t reply_size) = 0;
};
