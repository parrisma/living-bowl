#include <Arduino.h>
#include <ArduinoBLE.h>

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
constexpr uint32_t statusIntervalMs = 5000;
constexpr uint32_t blueLedFlashIntervalMs = 500;

BLEService testService(serviceUuid);
BLEAdvertisingData advertisementData;
BLEAdvertisingData scanResponseData;
BLECharacteristic protocolInfoCharacteristic(
    protocolInfoUuid,
    BLERead | BLEEncryption,
    sizeof(protocolInfoJson) - 1);
BLECharacteristic configRevisionCharacteristic(
    configRevisionUuid,
    BLERead | BLEIndicate | BLEEncryption,
    sizeof(uint32_t),
    true);

uint32_t configRevision = 1;
uint32_t connectedAtMs = 0;
uint32_t lastStatusMs = 0;
bool lastEncryptionState = false;
bool bleStarted = false;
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

void onConnected(BLEDevice device)
{
  connectedAtMs = millis();
  printLogPrefix();
  Serial.print("BLE client connected; address=");
  Serial.println(device.address());
}

void onDisconnected(BLEDevice device)
{
  const uint32_t connectionDurationMs = millis() - connectedAtMs;
  printLogPrefix();
  Serial.print("BLE client disconnected; address=");
  Serial.print(device.address());
  Serial.print("; connected_for_ms=");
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
    else
    {
      Serial.println("Unknown command. Send 'i' to increment Config Revision.");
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
  Serial.println("ATT MTU and pairing method are not exposed by ArduinoBLE; inspect them with the BLE client.");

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

  configRevisionCharacteristic.setEventHandler(BLESubscribed, onRevisionSubscribed);
  configRevisionCharacteristic.setEventHandler(BLEUnsubscribed, onRevisionUnsubscribed);
  protocolInfoCharacteristic.setEventHandler(BLERead, onProtocolInfoRead);
  configRevisionCharacteristic.setEventHandler(BLERead, onConfigRevisionRead);

  testService.addCharacteristic(protocolInfoCharacteristic);
  testService.addCharacteristic(configRevisionCharacteristic);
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
  Serial.println("Bond-key persistence is not implemented; bonded reconnect is unsupported in this test build.");
  Serial.println("Full-protocol bonded access remains blocked pending a separate implementation.");
  Serial.println("Send 'i' over serial while subscribed to trigger a Config Revision indication.");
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
    Serial.print(", revision_subscribed=");
    Serial.println(configRevisionCharacteristic.subscribed() ? "yes" : "no");
    }
  }

  updateBlueLed(connected);
}
