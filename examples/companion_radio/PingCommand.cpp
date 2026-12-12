#include "bot/commands/PingCommand.h"

#include <stdio.h>
#include <string.h>

namespace {

const char HEX_DIGITS[] = "0123456789ABCDEF";

// Positive, long-supported emojis as UTF-8 string literals.
const char* const POSITIVE_EMOJIS[] = {
    "\xF0\x9F\xA4\x97",  // U+1F917 Hugging Face
    "\xF0\x9F\x8E\x89",  // U+1F389 Party Popper
    "\xF0\x9F\x91\x8D",  // U+1F44D Thumbs Up
    "\xF0\x9F\x92\xAA",  // U+1F4AA Flexed Biceps
    "\xF0\x9F\x8C\x9E",  // U+1F31E Sun with Face
    "\xF0\x9F\x8C\x88",  // U+1F308 Rainbow
    "\xF0\x9F\x9A\x80",  // U+1F680 Rocket
    "\xE2\xAD\x90",      // U+2B50 Star
    "\xF0\x9F\x8D\x80",  // U+1F340 Four Leaf Clover
    "\xF0\x9F\x8C\xBB",  // U+1F33B Sunflower
    "\xF0\x9F\xA5\xB3",  // U+1F973 Partying Face
    "\xF0\x9F\x92\x9A",  // U+1F49A Green Heart
};
const int NUM_POSITIVE_EMOJIS = sizeof(POSITIVE_EMOJIS) / sizeof(POSITIVE_EMOJIS[0]);

union FloatBits {
  float f;
  uint32_t u;
};

// Pseudo-random but deterministic per request: varying fields produce varying
// emojis, identical inputs stay reproducible so tests stay stable.
size_t pickEmoji(const BotRequestContext& request) {
  uint32_t hash = 2166136261U;
  const char* requester = request.requester ? request.requester : "";
  for (const unsigned char* p = (const unsigned char*) requester; *p; p++) {
    hash = (hash ^ *p) * 16777619U;
  }
  const char* location = request.location ? request.location : "";
  for (const unsigned char* p = (const unsigned char*) location; *p; p++) {
    hash = (hash ^ *p) * 16777619U;
  }
  hash = (hash ^ (uint32_t) request.requester_key) * 16777619U;
  hash = (hash ^ (uint32_t) (request.requester_key >> 32)) * 16777619U;
  hash = (hash ^ (uint32_t) request.hops) * 16777619U;
  FloatBits snr_bits;
  FloatBits rssi_bits;
  snr_bits.f = request.snr;
  rssi_bits.f = request.rssi;
  hash = (hash ^ snr_bits.u) * 16777619U;
  hash = (hash ^ rssi_bits.u) * 16777619U;
  return hash % (uint32_t) NUM_POSITIVE_EMOJIS;
}

void formatPath(const BotRequestContext& request, char* output, size_t output_size) {
  if (!output || output_size == 0) {
    return;
  }
  output[0] = 0;

  if (request.path_count == 0) {
    snprintf(output, output_size, "%s", request.direct_route ? "direct" : "-");
    return;
  }
  if (!request.path || request.path_hash_size == 0 ||
      request.path_count > request.path_byte_length / request.path_hash_size) {
    snprintf(output, output_size, "-");
    return;
  }

  size_t entry_length = request.path_hash_size * 2;
  size_t separator_length = request.path_count > 1 ? 1 : 0;
  size_t total_length = request.path_count * entry_length +
      (request.path_count - 1) * separator_length;
  bool truncated = total_length + 1 > output_size;

  size_t used = 0;
  for (int i = 0; i < request.path_count; i++) {
    size_t current_separator = i ? 1 : 0;
    size_t required = current_separator + entry_length;
    size_t reserve = truncated ? 4 : 1;
    if (used + required + reserve > output_size) {
      break;
    }

    if (current_separator) {
      output[used++] = '.';
    }
    const uint8_t* hash = request.path + i * request.path_hash_size;
    for (int j = 0; j < request.path_hash_size; j++) {
      output[used++] = HEX_DIGITS[hash[j] >> 4];
      output[used++] = HEX_DIGITS[hash[j] & 0x0F];
    }
  }

  if (truncated && used + 4 <= output_size) {
    output[used++] = '.';
    output[used++] = '.';
    output[used++] = '.';
  }
  output[used] = 0;
}

}  // namespace

size_t PingCommand::handle(const BotRequestContext& request, char* reply, size_t reply_size) {
  if (!reply || reply_size == 0) {
    return 0;
  }
  reply[0] = 0;

  const char* requester = request.requester && *request.requester ? request.requester : "unknown";
  const char* location = request.location ? request.location : "";
  char prefix[160];
  int prefix_length;
  // The requester mention is only needed in a channel to address the sender.
  // In a DM the reply goes straight back to that one node.
  if (*location) {
    prefix_length = request.is_channel
        ? snprintf(prefix, sizeof(prefix), "@[%s] Pong aus %s hops=%u path=",
                   requester, location, (unsigned int) request.hops)
        : snprintf(prefix, sizeof(prefix), "Pong aus %s hops=%u path=",
                   location, (unsigned int) request.hops);
  } else {
    prefix_length = request.is_channel
        ? snprintf(prefix, sizeof(prefix), "@[%s] hops=%u path=",
                   requester, (unsigned int) request.hops)
        : snprintf(prefix, sizeof(prefix), "hops=%u path=",
                   (unsigned int) request.hops);
  }
  char suffix[64];
  int suffix_length = snprintf(suffix, sizeof(suffix), " snr=%.1fdB rssi=%.0fdBm",
                               request.snr, request.rssi);
  if (prefix_length < 0 || suffix_length < 0 ||
      (size_t) prefix_length >= sizeof(prefix) || (size_t) suffix_length >= sizeof(suffix)) {
    return 0;
  }

  size_t fixed_length = (size_t) prefix_length + (size_t) suffix_length;
  if (reply_size <= fixed_length + 1) {
    return 0;
  }
  size_t path_size = reply_size - fixed_length - 1;
  if (path_size > 64) {
    path_size = 64;
  }

  char path[65];
  formatPath(request, path, path_size + 1);
  int written = snprintf(reply, reply_size, "%s%s%s", prefix, path, suffix);
  if (written < 0 || (size_t) written >= reply_size) {
    reply[0] = 0;
    return 0;
  }

  if (request.use_emoji) {
    const char* emoji = POSITIVE_EMOJIS[pickEmoji(request)];
    size_t emoji_length = strlen(emoji);
    if ((size_t) written + 1 + emoji_length < reply_size) {
      strcpy(reply + written, " ");
      strcpy(reply + written + 1, emoji);
      written += 1 + (int) emoji_length;
    }
  }
  return (size_t) written;
}
