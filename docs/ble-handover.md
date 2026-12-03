# Handover: Arduino BLE Handshake Test

## Context

Please read the mobile project's
[BLE Settings Pull/Push Proposal](./ble-settings-pull-push-proposal.md) before
starting. That proposal defines a future protocol for pulling the Arduino's
complete settings and atomically pushing edited settings. It is not yet a
firmware implementation contract: the Arduino board, BLE stack, final UUIDs,
real setting ranges, and pairing capabilities still need confirmation.

The mobile app currently supports generic BLE discovery and connect/disconnect
only. It does **not** yet discover the proposed service or read its
characteristics. For this first test, use a generic BLE inspection app (for
example, nRF Connect) to verify the Arduino side; do not assume the Living Bowl
app can perform the protocol handshake yet.

## Request

In the Arduino project, create a small, separate BLE handshake test program.
Its purpose is to verify that the selected board can advertise, connect,
pair/encrypt if supported, discover a custom GATT service, and exchange the
minimum protocol-identification data. Keep it independent of production
firmware so it can be built and tested without changing controller behavior.

### Implement only this smoke-test surface

1. Advertise a clearly recognizable test device name and one custom test
   service.
2. Provide a readable **Protocol Info** characteristic containing protocol
   major/minor, settings schema version, test model name, firmware/test
   version, and a non-secret test device ID. A suitable test response is:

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

3. Provide a **Config Revision** characteristic that can be read as an
   unsigned 32-bit little-endian value and supports indications. Initialize it
   to `1`. Add a serial-console-only test command that increments this
   synthetic revision to confirm the client receives an indication; it must
   not change or persist device settings.
4. Require encrypted/bonded access for the handshake characteristics if the
   board and BLE stack support it. Report the exact pairing/security capability
   and any limitation; do not silently claim authenticated pairing if the
   hardware only offers unauthenticated “Just Works”.
   The current test build enforces link encryption but does not persist bond
   keys, so it cannot verify bonded reconnect. Report that as a test-build
   limitation and a blocker for the full settings protocol; do not infer that
   the board itself lacks bonding support.
5. Print concise connection, pairing, subscription, and read results to the
   serial console, without logging personal data or secrets.

Use temporary test UUIDs and label them as provisional in code and the test
instructions. Do not copy arbitrary UUIDs into the production proposal or
claim they are final. Report the UUIDs used so the mobile and Arduino projects
can agree on a final namespace later.

## Explicitly out of scope

- Do not add pump, mist, LED, or other actuator control.
- Do not implement settings reads/writes, the six settings groups,
  transactions, persistence, or production validation.
- Do not configure actuator pins or change existing controller behavior.
- The onboard blue RGB indicator may show BLE link status (solid when
  connected, blinking while disconnected); it is not an actuator output.
- Do not add Wi-Fi, cloud services, background BLE operation, or credentials.
- Do not modify the mobile app or represent this smoke test as completion of
  the settings pull/push protocol.

The test service may omit settings and transaction characteristics. Its
successful handshake proves only discovery, connection, security behavior,
Protocol Info reads, and Config Revision indications—not settings
compatibility.

## Test and report back

Build and run the test program on the actual Arduino board. Using a BLE
inspection app, verify:

1. The test device advertises and is discoverable from Android Bluetooth
   settings and a BLE inspection app. If settings does not list it, verify
   the advertisement in the inspection app to distinguish OS filtering from
   an advertising failure.
2. Verify that unauthenticated access to the handshake characteristics is
   denied, then connect and complete the configured pairing/encryption flow.
   Verify that access succeeds after security is established.
3. The custom service and both characteristics are discoverable.
4. Protocol Info returns the expected test identity and versions.
5. Config Revision reads as `1`; subscribing works; the serial test command
   produces the next indication.
6. Disconnect and reconnect work, and the test does not alter actuator
   outputs or production settings.

In your handover report, include the board and BLE library, build/upload steps,
temporary UUIDs, actual pairing/security mode, negotiated ATT MTU, test-app
results, and any board/library limitations. If the board cannot meet the
proposal's MTU 247 requirement or required pairing security, report that as a
design blocker before implementing the full settings protocol.

After this smoke test passes and the hardware constraints are known, the next
phase can implement the complete protocol in the proposal. Keep that work
separate from this handshake-only test.
