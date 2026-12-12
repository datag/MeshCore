#include "bot/BotCommandRegistry.h"

#include "bot/BotConfig.h"

#include <ctype.h>
#include <string.h>

namespace {

bool keywordsEqual(const char* left, const char* right) {
  while (*left && *right) {
    if (tolower((unsigned char) *left) != tolower((unsigned char) *right)) {
      return false;
    }
    left++;
    right++;
  }
  return *left == *right;
}

}  // namespace

bool BotCommandRegistry::registerCommand(BotCommand* command) {
  if (!command || !command->id() || !command->defaultKeyword() ||
      !BotConfig::validCommandId(command->id()) ||
      !BotConfig::validCommandKeyword(command->defaultKeyword()) ||
      _count >= MAX_COMMANDS || findById(command->id())) {
    return false;
  }
  for (int i = 0; i < _count; i++) {
    if (keywordsEqual(_commands[i]->defaultKeyword(), command->defaultKeyword())) {
      return false;
    }
  }
  _commands[_count++] = command;
  return true;
}

BotCommand* BotCommandRegistry::at(int index) const {
  if (index < 0 || index >= _count) {
    return NULL;
  }
  return _commands[index];
}

BotCommand* BotCommandRegistry::findById(const char* id) const {
  if (!id) {
    return NULL;
  }
  for (int i = 0; i < _count; i++) {
    if (strcmp(_commands[i]->id(), id) == 0) {
      return _commands[i];
    }
  }
  return NULL;
}
