#pragma once

#include "../BotCommand.h"

class PingCommand : public BotCommand {
public:
  const char* id() const override { return "ping"; }
  const char* defaultKeyword() const override { return "!ping"; }
  size_t handle(const BotRequestContext& request, char* reply, size_t reply_size) override;
};
