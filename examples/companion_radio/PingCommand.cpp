#include "bot/commands/PingCommand.h"

#include <stdio.h>
#include <string.h>

namespace {

const char HEX_DIGITS[] = "0123456789ABCDEF";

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
  return (size_t) written;
}
