#include "bot/store/DataStoreBotConfigStore.h"

#include <string.h>

uint8_t DataStoreBotConfigStore::load(uint8_t* data, uint8_t max_length) {
  if (!_store || !data || max_length == 0) {
    return 0;
  }

  uint8_t staging[256];
  uint8_t length = _store->getBlobByKey(_key, sizeof(_key), staging);
  if (length > max_length) {
    return 0;
  }
  memcpy(data, staging, length);
  return length;
}

bool DataStoreBotConfigStore::save(const uint8_t* data, uint8_t length) {
  return _store && data && length > 0 && _store->putBlobByKey(_key, sizeof(_key), data, length);
}
