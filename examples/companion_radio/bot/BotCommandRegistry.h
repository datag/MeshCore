#pragma once

#include "BotCommand.h"

class BotCommandRegistry {
public:
  static const int MAX_COMMANDS = 4;

  BotCommandRegistry() : _count(0) { }

  bool registerCommand(BotCommand* command);
  int size() const { return _count; }
  BotCommand* at(int index) const;
  BotCommand* findById(const char* id) const;

private:
  BotCommand* _commands[MAX_COMMANDS];
  int _count;
};
