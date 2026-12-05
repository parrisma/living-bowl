#include <Arduino.h>
#include <ArduinoBLE.h>
#include <utility/HCI.h>
#include "bond_store.h"

namespace
{
constexpr char deviceName[] = "LivingBowl-BLE-Test";
constexpr char protocolInfoJson[] =
    "{\"protocolMajor\":1,\"protocolMinor\":0,"
    "\"settingsSchemaVersion\":1,\"model\":\"BLE-HANDSHAKE-TEST\","
    "\"firmwareVersion\":\"0.1.0\",\"deviceId\":\"TEST-001\"}";
// Provisional smoke-test UUIDs; do not use as production UUIDs.
constexpr char serviceUuid[] = "B1E00000-6C1D-4A37-9C3F-65D6497B1000";
constexpr char protocolInfoUuid[] = "B1E00001-6C1D-4A37-9C3F-65D6497B1000";
constexpr char configRevisionUuid[] = "B1E00002-6C1D-4A37-9C3F-65D6497B1000";
constexpr char transportWriteUuid[] = "B1E00003-6C1D-4A37-9C3F-65D6497B1000";
constexpr char transportReadUuid[] = "B1E00004-6C1D-4A37-9C3F-65D6497B1000";
constexpr uint32_t statusIntervalMs = 5000;
constexpr uint32_t blueLedFlashIntervalMs = 500;

BLEService testService(serviceUuid);
BLEAdvertisingData advertisementData;
BLEAdvertisingData scanResponseData;
BLECharacteristic protocolInfoCharacteristic(
    protocolInfoUuid,
    BLERead | BLEEncryption | BLEBonded,
    sizeof(protocolInfoJson) - 1);
BLECharacteristic configRevisionCharacteristic(
    configRevisionUuid,
    BLERead | BLEIndicate | BLEEncryption | BLEBonded,
    sizeof(uint32_t),
    true);
BLECharacteristic transportWriteCharacteristic(
    transportWriteUuid, BLEWrite | BLEEncryption | BLEBonded, 240);
BLECharacteristic transportReadCharacteristic(
    transportReadUuid, BLERead | BLEEncryption | BLEBonded, 512);

uint32_t configRevision = 1;
uint32_t connectedAtMs = 0;
uint32_t lastStatusMs = 0;
bool lastEncryptionState = false;
bool bleStarted = false;
bool bondStorageFailed = false;
bool blueLedOn = false;
uint32_t lastBlueLedToggleMs = 0;

void printLogPrefix()
{
  Serial.print('[');
  Serial.print(millis());
  Serial.print(" ms] ");
}

void setBlueLed(bool on)
{
  digitalWrite(LEDB, on ? LOW : HIGH);
  blueLedOn = on;
  lastBlueLedToggleMs = millis();
}

void updateBlueLed(bool connected)
{
  if (connected)
  {
    if (!blueLedOn)
    {
      setBlueLed(true);
    }
    return;
  }

  const uint32_t nowMs = millis();
  if (static_cast<uint32_t>(nowMs - lastBlueLedToggleMs) >= blueLedFlashIntervalMs)
  {
    setBlueLed(!blueLedOn);
  }
}

bool writeConfigRevision()
{
  const uint8_t bytes[] = {
      static_cast<uint8_t>(configRevision & 0xFF),
      static_cast<uint8_t>((configRevision >> 8) & 0xFF),
      static_cast<uint8_t>((configRevision >> 16) & 0xFF),
      static_cast<uint8_t>((configRevision >> 24) & 0xFF)};
  return configRevisionCharacteristic.writeValue(bytes, sizeof(bytes)) ==
         static_cast<int>(sizeof(bytes));
}

void onConnected(BLEDevice)
{
  connectedAtMs = millis();
  printLogPrefix();
  Serial.println("BLE client connected");
}

void onDisconnected(BLEDevice)
{
  const uint32_t connectionDurationMs = millis() - connectedAtMs;
  printLogPrefix();
  Serial.print("BLE client disconnected; connected_for_ms=");
  Serial.println(connectionDurationMs);
  connectedAtMs = 0;
}

void onRevisionSubscribed(BLEDevice, BLECharacteristic)
{
  printLogPrefix();
  Serial.println("Config Revision indication subscription enabled");
}

void onRevisionUnsubscribed(BLEDevice, BLECharacteristic)
{
  printLogPrefix();
  Serial.println("Config Revision indication subscription disabled");
}

void onProtocolInfoRead(BLEDevice, BLECharacteristic)
{
  printLogPrefix();
  Serial.println("Protocol Info read request received");
}

void onConfigRevisionRead(BLEDevice, BLECharacteristic)
{
  printLogPrefix();
  Serial.print("Config Revision read request received: ");
  Serial.println(configRevision);
}

void onTransportWrite(BLEDevice, BLECharacteristic characteristic)
{
  bool allA = characteristic.valueLength() > 0;
  for (int i = 0; i < characteristic.valueLength(); ++i)
  {
    if (characteristic[i] != 'A')
    {
      allA = false;
      break;
    }
  }
  printLogPrefix();
  Serial.print("Test write bytes=");
  Serial.print(characteristic.valueLength());
  Serial.print("; all_A=");
  Serial.println(allA ? "yes" : "no");
}

bool setTransportReadLength(int length)
{
  uint8_t bytes[512];
  for (int i = 0; i < length; ++i)
  {
    bytes[i] = static_cast<uint8_t>('A' + (i % 26));
  }
  if (transportReadCharacteristic.writeValue(bytes, length) != length)
  {
    printLogPrefix();
    Serial.println("ERROR: failed to initialize transport read value");
    return false;
  }
  printLogPrefix();
  Serial.print("Test read bytes=");
  Serial.println(length);
  return true;
}

void incrementConfigRevision()
{
  if (!BLE.connected())
  {
    printLogPrefix();
    Serial.println("Revision unchanged: no BLE client connected");
    return;
  }

  if (!configRevisionCharacteristic.subscribed())
  {
    printLogPrefix();
    Serial.println("Revision unchanged: Config Revision is not subscribed");
    return;
  }

  if (configRevision == UINT32_MAX)
  {
    printLogPrefix();
    Serial.println("Revision unchanged: synthetic revision reached its maximum");
    return;
  }

  ++configRevision;
  if (!writeConfigRevision())
  {
    printLogPrefix();
    Serial.println("ERROR: revision updated but indication transmission failed");
    return;
  }

  printLogPrefix();
  Serial.print("Config Revision indicated: ");
  Serial.println(configRevision);
}

void printMtuLimit()
{
  uint16_t packetLength = 0;
  uint8_t packetCount = 0;
  printLogPrefix();
  if (HCI.readLeBufferSize(packetLength, packetCount) != 0 || packetLength < 9)
  {
    Serial.println("ERROR: unable to determine the controller ATT MTU limit");
    return;
  }

  Serial.print("Controller LE buffer bytes=");
  Serial.print(packetLength);
  Serial.print("; ArduinoBLE maximum ATT MTU=");
  Serial.println(packetLength - 9);
}

void processSerialCommands()
{
  while (Serial.available() > 0)
  {
    const char command = static_cast<char>(Serial.read());
    if (command == '\r' || command == '\n')
    {
      continue;
    }

    if (command == 'i' || command == 'I')
    {
      incrementConfigRevision();
    }
    else if (command == 'm' || command == 'M')
    {
      printMtuLimit();
    }
    else if (command == 'l')
    {
      setTransportReadLength(488);
    }
    else if (command == 'L')
    {
      setTransportReadLength(512);
    }
    else
    {
      Serial.println("Unknown command. Use 'i', 'm', 'l' (488-byte read) or 'L' (512-byte read).");
    }
  }
}
} // namespace

void setup()
{
  Serial.begin(115200);
  pinMode(LEDB, OUTPUT);
  digitalWrite(LEDB, HIGH);
  lastBlueLedToggleMs = millis();

  Serial.println("Starting provisional BLE handshake test");
  Serial.println("Provisional service UUID: B1E00000-6C1D-4A37-9C3F-65D6497B1000");
  Serial.println("Provisional Protocol Info UUID: B1E00001-6C1D-4A37-9C3F-65D6497B1000");
  Serial.println("Provisional Config Revision UUID: B1E00002-6C1D-4A37-9C3F-65D6497B1000");
  Serial.println("Inspect the pairing method with the BLE client.");

  if (!beginBondStore())
  {
    bondStorageFailed = true;
    Serial.println("ERROR: BLE start blocked by bond storage failure");
    return;
  }

  if (!BLE.begin())
  {
    Serial.println("ERROR: BLE initialization failed");
    return;
  }
  bleStarted = true;

  if (protocolInfoCharacteristic.writeValue(
          protocolInfoJson,
          sizeof(protocolInfoJson) - 1) !=
      static_cast<int>(sizeof(protocolInfoJson) - 1))
  {
    Serial.println("ERROR: failed to initialize Protocol Info");
    BLE.end();
    bleStarted = false;
    return;
  }
  if (!writeConfigRevision())
  {
    Serial.println("ERROR: failed to initialize Config Revision");
    BLE.end();
    bleStarted = false;
    return;
  }
  if (!setTransportReadLength(512))
  {
    BLE.end();
    bleStarted = false;
    return;
  }

  configRevisionCharacteristic.setEventHandler(BLESubscribed, onRevisionSubscribed);
  configRevisionCharacteristic.setEventHandler(BLEUnsubscribed, onRevisionUnsubscribed);
  protocolInfoCharacteristic.setEventHandler(BLERead, onProtocolInfoRead);
  configRevisionCharacteristic.setEventHandler(BLERead, onConfigRevisionRead);
  transportWriteCharacteristic.setEventHandler(BLEWritten, onTransportWrite);

  testService.addCharacteristic(protocolInfoCharacteristic);
  testService.addCharacteristic(configRevisionCharacteristic);
  testService.addCharacteristic(transportWriteCharacteristic);
  testService.addCharacteristic(transportReadCharacteristic);
  BLE.addService(testService);

  if (!advertisementData.setFlags(
          BLEFlagsGeneralDiscoverable | BLEFlagsBREDRNotSupported) ||
      !advertisementData.setLocalName(deviceName) ||
      !scanResponseData.setAdvertisedService(testService))
  {
    Serial.println("ERROR: BLE advertising data exceeds the supported payload");
    BLE.end();
    bleStarted = false;
    return;
  }

  BLE.setAdvertisingData(advertisementData);
  BLE.setScanResponseData(scanResponseData);
  BLE.setConnectable(true);
  BLE.setDeviceName(deviceName);
  BLE.setPairable(YES);
  BLE.setEventHandler(BLEConnected, onConnected);
  BLE.setEventHandler(BLEDisconnected, onDisconnected);

  if (!BLE.pairable())
  {
    Serial.println("ERROR: BLE pairing could not be enabled; security test is blocked");
  }
  else
  {
    Serial.println("BLE pairing enabled");
  }

  if (!BLE.advertise())
  {
    Serial.println("ERROR: BLE advertising failed");
    bleStarted = false;
    BLE.end();
    return;
  }

  Serial.print("Advertising as ");
  Serial.println(deviceName);
  Serial.println("Handshake characteristics require BLE encryption.");
  Serial.println("Verify pairing authentication with the BLE client.");
  Serial.println("Mock bond storage is not production-protected; verify bonded reconnect after reboot.");
  Serial.println("Test characteristics require an encrypted, recognized bond.");
  Serial.println("Send 'i' over serial while subscribed to trigger a Config Revision indication.");
  Serial.println("Send 'm' over serial to report the controller's ATT MTU limit.");
  Serial.println("Test write B1E00003 accepts up to 240 bytes; test read B1E00004 starts at 512 bytes.");
  Serial.println("Send 'l' or 'L' for 488-byte or 512-byte test reads.");
}

void loop()
{
  bool connected = false;
  if (bleStarted)
  {
    BLE.poll();
    processSerialCommands();

    connected = BLE.connected();
    const bool encrypted = connected && BLE.paired();
    if (encrypted != lastEncryptionState)
    {
      lastEncryptionState = encrypted;
    printLogPrefix();
      Serial.println(encrypted
                         ? "BLE link encryption active"
                         : "BLE link encryption inactive");
    }

    const uint32_t nowMs = millis();
    if (Serial && static_cast<uint32_t>(nowMs - lastStatusMs) >= statusIntervalMs)
    {
    lastStatusMs = nowMs;
    printLogPrefix();
    Serial.print("BLE status: connected=");
    Serial.print(connected ? "yes" : "no");
    Serial.print(", encrypted=");
    Serial.print(encrypted ? "yes" : "no");
    Serial.print(", mtu=");
    if (connected)
    {
      const uint16_t mtu = BLE.central().mtu();
      if (mtu != 0)
      {
        Serial.print(mtu);
      }
      else
      {
        Serial.print("unavailable");
      }
    }
    else
    {
      Serial.print("unavailable");
    }
    Serial.print(", bonds=");
    Serial.print(bondCount());
    Serial.print(", revision_subscribed=");
    Serial.println(configRevisionCharacteristic.subscribed() ? "yes" : "no");
    }
  }
  else if (bondStorageFailed && Serial &&
           static_cast<uint32_t>(millis() - lastStatusMs) >= statusIntervalMs)
  {
    lastStatusMs = millis();
    Serial.println("ERROR: BLE start blocked by bond storage failure");
  }

  updateBlueLed(connected);
}
