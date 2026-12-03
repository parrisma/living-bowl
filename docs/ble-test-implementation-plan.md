# BLE Test Program Implementation Plan

This plan turns the scope in [`ble-test-program-proposal.md`](./ble-test-program-proposal.md)
into small, verifiable steps. Keep the existing controller firmware unchanged.
Use a BLE inspection app for hardware checks; the mobile app is not part of
this test.

## Steps

1. **Confirm the baseline**
   - Build the current `nano33ble` environment before making changes.
   - Record the board and PlatformIO platform in use.
   - **Checkpoint:** the existing firmware builds successfully.

2. **Confirm the BLE library**
   - Select a library version compatible with the Nano 33 BLE and current
     PlatformIO platform.
   - Verify from its supported features whether it can advertise, expose
     readable/indicate characteristics, negotiate/report ATT MTU, and enforce
     encrypted/bonded access.
     - If the library cannot provide advertising, GATT reads, or indications,
       select another library or report a blocker. If security enforcement or
       MTU reporting is unavailable, continue only if those capabilities can be
       independently measured; otherwise report them as unverified blockers.
       Do not assume pairing or security support.

3. **Isolate the test build**
   - Add `src/ble_test.cpp` and a dedicated `nano33ble-ble-test` environment.
   - Configure source filters so the default environment compiles only
     `src/main.cpp` and the test environment compiles only `src/ble_test.cpp`.
   - Add the BLE dependency to the test environment where PlatformIO permits.
   - **Checkpoint:** build both environments and confirm neither includes
     both sketches.

4. **Add advertising and the test service**
   - Add the recognizable test name to the primary advertising packet and
     place the service UUID in scan-response data, using temporary,
     clearly-labelled provisional UUIDs.
   - Start advertising without setting up actuator pins.
   - **Checkpoint:** check visibility in Android Bluetooth settings and a BLE
     inspection app; the service should appear in the inspection app. If
     Android settings omits it, distinguish OS filtering from an advertising
     failure before changing the GATT design.

5. **Add Protocol Info**
   - Add the readable JSON characteristic using the sample values in the
     proposal.
   - **Checkpoint:** read it from the inspection app and verify every field.

6. **Add Config Revision**
   - Add the readable, indicating characteristic with the initial value `1`
     encoded as an unsigned 32-bit little-endian integer.
   - Subscribe from the inspection app and verify the initial read.
   - Add a serial-only command to increment the synthetic revision and send
     an indication. Do not connect this command to settings.
   - **Checkpoint:** verify the next indication after incrementing.

7. **Measure connection security and MTU**
   - Before pairing, attempt to read the handshake characteristics and verify
     protected access is denied. Then connect and attempt the supported
     pairing/encryption flow; verify access succeeds once security is
     established.
   - Determine whether access is actually encrypted and whether pairing is
     authenticated; report “Just Works” accurately if that is the mode.
   - This test build does not configure persistent bond-key storage. Mark
     bonded reconnect as unsupported by this build and keep full-protocol
     readiness blocked; do not treat this as proof that the board itself
     cannot support bonding.
   - Record the negotiated ATT MTU.
   - **Decision gate:** inability to enforce the required security or
     negotiate MTU 247 blocks the full settings protocol. Record the measured
     limitation; do not add fallback framing or claim readiness.

8. **Run the hardware smoke test**
   - Upload the test environment to the actual board.
   - Use only the onboard blue RGB indicator for BLE status: solid while
     connected and blinking while disconnected. Do not configure actuator
     outputs.
   - Verify advertising, connection, service and characteristic discovery,
     Protocol Info reads, Config Revision read/indication, and disconnect /
     reconnect using the inspection app.
   - Confirm no actuator output or production setting is changed.
   - **Checkpoint:** record each result as pass, fail, or unsupported.

9. **Verify isolation and report**
   - Rebuild the default environment to confirm the controller build still
     succeeds.
   - Report the BLE library/version, build and upload commands, temporary
     UUIDs, security mode, ATT MTU, inspection-app results, and limitations.
   - Mark full-protocol readiness blocked if a required security or MTU
     capability is missing.

## Completion

The test is complete when the isolated test firmware builds and its supported
handshake behavior is verified on the board, with unsupported capabilities
clearly reported. Proceed to the settings protocol only after its UUID,
security, MTU, and firmware-range decisions are resolved as described in
[`ble-proposal.md`](./ble-proposal.md).
