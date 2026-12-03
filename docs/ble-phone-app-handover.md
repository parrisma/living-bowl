# BLE Test Device Handover for the Phone App

## Goal

Use the phone app's BLE client to scan for and connect to the Arduino
handshake-test firmware. Verify discovery, encryption-triggered access,
Protocol Info, Config Revision, and its indication. This is a smoke test only:
do not enable pump, mist, LED-actuator, or settings controls.

## Device and advertisement

- **Board:** Arduino Nano 33 BLE
- **BLE library:** ArduinoBLE 2.1.1
- **Advertised name:** `LivingBowl-BLE-Test`
- The full name is in the primary advertisement. The custom service UUID is
  in the scan response.
- The advertisement is general-discoverable and connectable. Pairing is
  enabled by the firmware.
- These values and UUIDs are provisional test identifiers, not the production
  BLE namespace.

Scan broadly or filter by the advertised name. Do not rely only on a service
UUID scan filter, since the UUID is carried in scan-response data. Use the
phone app's BLE APIs rather than assuming Android's built-in Bluetooth
settings will display every custom GATT peripheral. If settings omits the
device, compare with a BLE inspection app such as nRF Connect.

## GATT contract

Service UUID:

```text
B1E00000-6C1D-4A37-9C3F-65D6497B1000
```

| Characteristic | UUID | Properties and expected value |
|---|---|---|
| Protocol Info | `B1E00001-6C1D-4A37-9C3F-65D6497B1000` | Read; UTF-8 JSON shown below |
| Config Revision | `B1E00002-6C1D-4A37-9C3F-65D6497B1000` | Read, Indicate; 4-byte unsigned little-endian integer, initially `1` (`01 00 00 00`) |

Expected Protocol Info:

```json
{
  "protocolMajor": 1,
  "protocolMinor": 0,
  "settingsSchemaVersion": 1,
  "model": "BLE-HANDSHAKE-TEST",
  "firmwareVersion": "0.1.0",
  "deviceId": "TEST-001"
}
```

## Security behavior and limitations

- Both characteristics require BLE link encryption. If an initial read fails
  because the link is not encrypted, invoke the platform's normal BLE pairing
  flow as needed, then retry the read.
- Pairing is enabled, but the firmware does not configure passkey/MITM
  authentication or persist bond keys. Treat this as an encryption smoke
  test, not authenticated or durable bonding. A reconnect may require pairing
  again. Do not claim that bonded reconnect has passed.
- This test uses the local ArduinoBLE 2.1.1 copy in `lib/ArduinoBLE`, patched
  so an unencrypted characteristic read receives only an insufficient
  encryption error. The client must retry after encryption; the library no
  longer sends a second response to that read when encryption starts. This is
  an experimental disconnect investigation, not a validated production fix.
- Raw HCI serial tracing is disabled in the current build. Enabling it can
  expose pairing material and identifiers and may affect timing; keep any
  traces private.
- The test build has no settings-write or actuator-control characteristics.
  Do not send writes to unrelated characteristics or use this test device to
  enable the app's production controls.
- The firmware cannot report its negotiated ATT MTU through ArduinoBLE's
  public API. Record the phone-side negotiated value if available. MTU 247 is
  a requirement of the future settings protocol, not a prerequisite for this
  handshake smoke test.

## Test steps

1. Confirm the test firmware is running on the Nano 33 BLE. The onboard blue
   indicator blinks while disconnected and is solid while connected.
2. Scan for `LivingBowl-BLE-Test`; do not identify the device by BLE address
   or advertised name alone.
3. Connect and discover the exact provisional service UUID above.
4. Discover both characteristics. Read Protocol Info and verify every field.
   Read Config Revision and verify the four bytes decode to `1`.
5. Subscribe to Config Revision indications. With the phone still connected,
   send lowercase `i` in the board's serial console. Expect the next
   indication to contain `02 00 00 00`. This synthetic command does not
   change or persist device settings.
6. Disconnect and reconnect. Record whether encryption is re-established
   automatically or pairing must be repeated; this test firmware does not
   retain bond keys.
7. Record phone model/OS, app BLE library, scan/connect results, any pairing
   prompt or error, characteristic read values, indication result, and
   negotiated MTU if available.

## Current validation status

The test firmware builds in PlatformIO environment `nano33ble-ble-test` and
has been uploaded to the Nano 33 BLE. Android phone scanning and GATT behavior
have not yet been verified. A Windows Bluetooth Settings scan did not list
the test name; that result does not establish whether Android will show it or
whether a BLE scanner can see it.

For the complete firmware test scope and production-protocol constraints,
see [`ble-handover.md`](./ble-handover.md) and
[`ble-proposal.md`](./ble-proposal.md).
