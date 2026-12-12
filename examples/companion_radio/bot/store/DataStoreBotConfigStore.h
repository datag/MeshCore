#pragma once

#include "../../DataStore.h"
#include "../BotConfig.h"

class DataStoreBotConfigStore : public BotConfigStore {
public:
  explicit DataStoreBotConfigStore(DataStore& store) : _store(&store) { }

  uint8_t load(uint8_t* data, uint8_t max_length) override;
  bool save(const uint8_t* data, uint8_t length) override;

private:
  DataStore* _store;
  uint8_t _key[8] = {'b', 'o', 't', 'c', 'f', 'g', '0', '0'};
};
