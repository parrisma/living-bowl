#include "bond_store.h"

#include <Arduino.h>
#include <ArduinoBLE.h>
#include <kv_config.h>
#include <kvstore_global_api.h>
#include <platform/mbed_error.h>
#include <new>
#include <string.h>

namespace
{
constexpr char storageKey[] = "/kv/livingbowl-test-bonds";
constexpr uint8_t storageVersion = 1;
constexpr uint8_t maxBonds = 4;

struct Bond
{
  uint8_t addressType;
  uint8_t address[6];
  uint8_t irk[16];
  uint8_t ltk[16];
};

struct BondDatabase
{
  uint8_t version;
  uint8_t count;
  Bond bonds[maxBonds];
};

BondDatabase database = {storageVersion, 0, {}};
Bond pendingBond = {};
bool pendingIdentity = false;

void logStorageError(const char *operation, int error)
{
  Serial.print("ERROR: bond storage ");
  Serial.print(operation);
  Serial.print(" failed: ");
  Serial.println(error);
}

int storeIdentity(uint8_t addressType, uint8_t *address, uint8_t *irk)
{
  if (addressType > 1)
  {
    Serial.println("ERROR: unsupported bond identity address type");
    return 0;
  }
  pendingBond = {};
  pendingBond.addressType = addressType;
  memcpy(pendingBond.address, address, sizeof(pendingBond.address));
  memcpy(pendingBond.irk, irk, sizeof(pendingBond.irk));
  pendingIdentity = true;
  return 1;
}

int storeLTK(uint8_t *address, uint8_t *ltk)
{
  if (!pendingIdentity || memcmp(address, pendingBond.address, sizeof(pendingBond.address)) != 0)
  {
    Serial.println("ERROR: bond key has no matching identity");
    pendingIdentity = false;
    memset(&pendingBond, 0, sizeof(pendingBond));
    return 0;
  }
  memcpy(pendingBond.ltk, ltk, sizeof(pendingBond.ltk));
  BondDatabase updated = database;
  uint8_t index = 0;
  while (index < updated.count &&
         memcmp(updated.bonds[index].address, address, sizeof(pendingBond.address)) != 0)
  {
    ++index;
  }
  if (index == maxBonds)
  {
    Serial.println("ERROR: mock bond storage is full");
    pendingIdentity = false;
    memset(&pendingBond, 0, sizeof(pendingBond));
    return 0;
  }
  if (index < updated.count && updated.bonds[index].addressType != pendingBond.addressType)
  {
    Serial.println("ERROR: ambiguous bond identity address");
    pendingIdentity = false;
    memset(&pendingBond, 0, sizeof(pendingBond));
    return 0;
  }
  updated.bonds[index] = pendingBond;
  if (index == updated.count)
  {
    ++updated.count;
  }
  const int result = kv_set(storageKey, &updated, sizeof(updated), 0);
  pendingIdentity = false;
  memset(&pendingBond, 0, sizeof(pendingBond));
  if (result != MBED_SUCCESS)
  {
    logStorageError("write", result);
    return 0;
  }
  database = updated;
  Serial.println("Mock bond stored");
  return 1;
}

int getLTK(uint8_t *address, uint8_t *ltk)
{
  for (uint8_t i = 0; i < database.count; ++i)
  {
    if (memcmp(database.bonds[i].address, address, sizeof(database.bonds[i].address)) == 0)
    {
      memcpy(ltk, database.bonds[i].ltk, sizeof(database.bonds[i].ltk));
      return 1;
    }
  }
  return 0;
}

int getIRKs(uint8_t *count, uint8_t **addressTypes, uint8_t ***addresses, uint8_t ***irks)
{
  *count = 0;
  *addressTypes = nullptr;
  *addresses = nullptr;
  *irks = nullptr;
  if (database.count == 0)
  {
    return 1;
  }

  uint8_t *types = new (std::nothrow) uint8_t[database.count];
  uint8_t **addressList = new (std::nothrow) uint8_t *[database.count]();
  uint8_t **irkList = new (std::nothrow) uint8_t *[database.count]();
  bool allocated = types && addressList && irkList;
  for (uint8_t i = 0; allocated && i < database.count; ++i)
  {
    addressList[i] = new (std::nothrow) uint8_t[6];
    irkList[i] = new (std::nothrow) uint8_t[16];
    allocated = addressList[i] && irkList[i];
    if (allocated)
    {
      types[i] = database.bonds[i].addressType;
      memcpy(addressList[i], database.bonds[i].address, 6);
      memcpy(irkList[i], database.bonds[i].irk, 16);
    }
  }
  if (!allocated)
  {
    for (uint8_t i = 0; i < database.count; ++i)
    {
      if (addressList) delete[] addressList[i];
      if (irkList) delete[] irkList[i];
    }
    delete[] types;
    delete[] addressList;
    delete[] irkList;
    Serial.println("ERROR: unable to allocate bond lookup");
    return 0;
  }
  *count = database.count;
  *addressTypes = types;
  *addresses = addressList;
  *irks = irkList;
  return 1;
}
} // namespace

bool beginBondStore()
{
  int result = kv_init_storage_config();
  if (result != MBED_SUCCESS)
  {
    logStorageError("initialization", result);
    return false;
  }
  size_t size = 0;
  result = kv_get(storageKey, &database, sizeof(database), &size);
  if (result == MBED_ERROR_ITEM_NOT_FOUND)
  {
    database = {storageVersion, 0, {}};
  }
  else if (result != MBED_SUCCESS)
  {
    logStorageError("read", result);
    return false;
  }
  else if (size != sizeof(database) || database.version != storageVersion || database.count > maxBonds)
  {
    Serial.println("ERROR: invalid mock bond storage");
    return false;
  }

  BLE.setStoreIdentity(storeIdentity);
  BLE.setStoreLTK(storeLTK);
  BLE.setGetLTK(getLTK);
  BLE.setGetIRKs(getIRKs);
  Serial.print("Mock bond storage ready; bonds=");
  Serial.println(database.count);
  return true;
}

unsigned int bondCount()
{
  return database.count;
}
