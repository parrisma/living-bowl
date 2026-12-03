# BLE Handshake Test Program Proposal

## Purpose

Create a small, standalone Arduino program to verify BLE discovery,
connection, security behavior, and the minimum protocol handshake on the
selected board. This is a hardware smoke test for the later settings protocol;
it is not a settings implementation or a change to the controller firmware.

This proposal follows the test scope in
[`ble-handover.md`](./ble-handover.md) and treats
[`ble-proposal.md`](./ble-proposal.md) as the future settings-protocol
direction. The full protocol's security requirements are described in
`ble-proposal.md`; this test does not implement the final UUID allocation,
settings characteristics, transactions, or production security enforcement.

## Current project context

The current PlatformIO target is the Arduino Nano 33 BLE using the Arduino
framework. The existing firmware is in `src/main.cpp` and configures pump and
LED outputs. The BLE test must not compile alongside or modify that
controller program, and must not initialize or write actuator pins.

The project currently has no declared BLE library dependency. Before
implementation, select and pin a BLE library version compatible with the
Nano 33 BLE and the project's PlatformIO platform. Do not assume its pairing,
bonding, encryption, or MTU features until verified on hardware.

## Proposed implementation

### Build isolation

- Add a separate BLE test source file, such as `src/ble_test.cpp`, containing
  its own `setup()` and `loop()`.
- Add a dedicated PlatformIO environment, such as
  `[env:nano33ble-ble-test]`, that inherits the current board and framework
  settings but compiles only the BLE test source.
- Keep the existing default environment selecting only `src/main.cpp`; avoid
  duplicate `setup()`/`loop()` definitions and ensure the default firmware
  build remains unchanged.
- Scope the BLE library dependency to the test environment where possible.
  Keep the production environment free of BLE changes unless a later,
  separately reviewed implementation requires them.

### GATT smoke-test surface

The program will advertise a recognizable test device name and one custom
128-bit test service. Its service will expose only:

Place the full device name in the primary advertising packet and the service
UUID in scan-response data. This favors visibility in phone Bluetooth
discovery lists while allowing active BLE scanners to identify the custom
service. Android's built-in settings may still filter arbitrary custom BLE
devices, so verify there as well as with a BLE inspection app.

| Characteristic | Properties | Test value |
|---|---|---|
| Protocol Info | Read | UTF-8 JSON with protocol major/minor, settings schema version, model, test firmware version, and non-secret test device ID |
| Config Revision | Read, Indicate | Unsigned 32-bit little-endian value, initially `1` |

Use the sample identity from the handover for Protocol Info:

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

Select temporary UUIDs for the test service and characteristics during
implementation. Label them provisional in source and test instructions, and
record their exact values in the test report. Do not present them as the final
Living Bowl UUID namespace.

Provide a serial-console-only command that increments the synthetic revision
and sends an indication. This command must not read, change, or persist
controller settings; it exists only to exercise the indication path.

### Security and diagnostics

- Require encrypted/bonded access to the handshake characteristics if the
  selected board and library support it.
- Test the actual pairing flow and report what the board enforces. In
  particular, distinguish authenticated pairing from unauthenticated “Just
  Works”; do not describe the latter as authenticated.
- This test build enforces link encryption but does not persist bond keys.
  Bonded reconnect is therefore unsupported by this build and remains a
  blocker for the full settings protocol; this is not proof that the board
  cannot support bonding.
- Print concise connection, pairing/security, indication-subscription, and
  characteristic-read results to the serial console. Do not log personal
  data, secrets, or credentials.
- Determine and report the negotiated ATT MTU. The full settings proposal
  requires MTU 247 for V1 writes; failure to meet that requirement is a
  blocker for the full protocol, not a reason to expand this smoke test with
  chunking or long-write behavior.

## Explicitly out of scope

- Pump, mist, LED, or other actuator control; pin configuration; and changes
  to the existing controller behavior.
- Settings reads or writes, settings groups, validation, transactions,
  persistence, or production configuration changes.
- Wi-Fi, cloud services, background BLE operation, mobile-app changes, or
  credentials.
- Final production UUID allocation or implementation of the complete
  settings protocol.

The onboard blue RGB indicator may show BLE link status (solid when connected,
blinking while disconnected); it is not an actuator output.

The test demonstrates only advertising, connection, observed security
behavior, Protocol Info reads, Config Revision reads, and Config Revision
indications. It does not establish settings compatibility or authorize the
mobile app to control the device.

## Verification plan

Build both the default environment and the BLE test environment to confirm
that source selection is isolated and existing firmware still builds. Upload
the test environment to the actual Nano 33 BLE and use a generic BLE
inspection app, such as nRF Connect, to verify:

1. The test device advertises and is discoverable under its test name from
   Android Bluetooth settings and a BLE inspection app. If Android settings
   does not list it, verify the advertisement with the inspection app to
   distinguish OS filtering from an advertising failure.
2. Verify that unauthenticated access to the handshake characteristics is
   denied, then attempt the configured pairing/encryption flow and verify
   access succeeds once security is established. If the board or library
   cannot enforce encrypted/bonded access, record the exact limitation and
   do not mark security validation as passed.
3. The provisional service and both characteristics are discoverable.
4. Protocol Info returns the expected identity and version fields.
5. Config Revision reads as `1`; subscribing works; the serial command causes
   the next indication.
6. Disconnect and reconnect work, without changing actuator outputs or
   production settings.

Record the board, PlatformIO environment, BLE library and version,
build/upload commands, provisional UUIDs, actual pairing/security mode,
negotiated ATT MTU, test-app results, and any board/library limitations.
Report any inability to enforce the required security or negotiate MTU 247
as a design blocker before beginning the full settings protocol. The smoke
test can still document other verified behavior, but it does not establish
full-protocol readiness when either capability is missing.

## Acceptance criteria

- The BLE test has a dedicated build environment and does not change the
  default firmware's source selection or behavior.
- The test service exposes exactly the handshake information described
  above, with revision initialized to `1`.
- Reads and indications pass on the actual board using a BLE inspection app.
- Security and MTU capabilities are measured and reported accurately,
  including limitations; missing required capabilities explicitly block the
  full settings protocol rather than being reported as a successful security
  or readiness check.
- The test neither initializes nor actuates hardware outputs and does not
  modify or persist production settings.
- The test report identifies temporary UUIDs as provisional and lists the
  evidence needed to decide whether to proceed with the full protocol.

## Next phase

After the smoke test confirms hardware and library capabilities, resolve the
full protocol's remaining decisions—final UUID allocation, supported security
method, MTU compatibility, and firmware settings bounds—before implementing
the settings pull/push contract. Keep that implementation separate from this
test program.
